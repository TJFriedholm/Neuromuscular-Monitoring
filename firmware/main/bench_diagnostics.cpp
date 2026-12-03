// Bench diagnostics. ADC checks / zero-only digipot check; no START or pulses.
#include <cstdint>
#include <cstdio>

#include "bsp/display.h"
#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "lvgl.h"

#include "inactive_controls.hpp"
#include "shield/board.hpp"
#include "nmt_bench_diag/scan.hpp"
#include "nmt_bench_diag/adc_registers.hpp"
#include "nmt_bench_diag/adc_write_restore.hpp"
#include "nmt_bench_diag/digipot_zero.hpp"

#ifndef NMT_PCB_JUMPER_SCAN
#error "Select the diagnostic bus through firmware/CMakeLists.txt"
#endif
#ifndef NMT_ADC_REGISTER_CHECK
#error "Select the ADC check through firmware/CMakeLists.txt"
#endif
#ifndef NMT_ADC_WRITE_RESTORE
#error "Select the ADC write/restore check through firmware/CMakeLists.txt"
#endif
#ifndef NMT_DIGIPOT_ZERO_CHECK
#error "Select the digipot check through firmware/CMakeLists.txt"
#endif

extern "C" {
LV_FONT_DECLARE(plex_sans_32)
}

namespace {
constexpr char kTag[] = "nmt_diag";
constexpr int kProbeTimeoutMs = 20;
constexpr bool kPcbJumpers = NMT_PCB_JUMPER_SCAN != 0;
constexpr bool kAdcRegisters = NMT_ADC_REGISTER_CHECK != 0;
constexpr bool kAdcWriteRestore = NMT_ADC_WRITE_RESTORE != 0;
constexpr bool kDigipotZero = NMT_DIGIPOT_ZERO_CHECK != 0;
static_assert(!kDigipotZero || (kAdcRegisters && !kAdcWriteRestore),
              "Digipot check requires ADC read-only selection");
static_assert(!kAdcWriteRestore || kAdcRegisters, "Write/restore requires ADC register reads");
static_assert(!kAdcRegisters || kPcbJumpers, "ADC commands require the separate PCB bus");
constexpr auto kPcbSda = static_cast<gpio_num_t>(shield::kShieldI2cSdaGpio);
constexpr auto kPcbScl = static_cast<gpio_num_t>(shield::kShieldI2cSclGpio);
static_assert(CONFIG_IDF_TARGET_ESP32P4, "This mapping is for ESP32-P4 only");
static_assert(CONFIG_BSP_I2C_NUM == shield::kBoardI2cPort,
              "BSP must keep I2C port 1; the shield owns port 0");

struct Result {
    nmt_bench_diag::ScanReport scan;
    nmt_bench_diag::AdcRegisterReport adc;
    nmt_bench_diag::AdcWriteRestoreReport write_restore;
    nmt_bench_diag::DigipotZeroReport digipot;
    bool adc_attempted = false;
    esp_err_t error = ESP_OK;
};
struct ProbeContext {
    i2c_master_bus_handle_t bus = nullptr;
    esp_err_t last_error = ESP_OK;
};
QueueHandle_t g_result_queue = nullptr;
lv_obj_t* g_status = nullptr;
unsigned g_touch_count = 0;

void on_touch_check(lv_event_t* event) {
    auto* label = static_cast<lv_obj_t*>(lv_event_get_user_data(event));
    char text[48];
    std::snprintf(text, sizeof text, "Touch check: %u", ++g_touch_count);
    lv_label_set_text(label, text);
}

nmt_bench_diag::ProbeResult probe(void* opaque, std::uint8_t address) {
    auto& context = *static_cast<ProbeContext*>(opaque);
    const esp_err_t error = i2c_master_probe(context.bus, address, kProbeTimeoutMs);
    // Yield between transactions; touch continues on the BSP-owned bus.
    vTaskDelay(1);
    if (error == ESP_OK) {
        ESP_LOGI(kTag, "ACK at 0x%02X (identity not established)", address);
        return nmt_bench_diag::ProbeResult::Ack;
    }
    if (error == ESP_ERR_NOT_FOUND) return nmt_bench_diag::ProbeResult::Nack;
    context.last_error = error;
    ESP_LOGE(kTag, "Probe 0x%02X failed: %s; aborting scan", address,
             esp_err_to_name(error));
    return nmt_bench_diag::ProbeResult::TransportError;
}

struct AdcContext {
    i2c_master_dev_handle_t device = nullptr;
    esp_err_t last_error = ESP_OK;
    esp_err_t first_error = ESP_OK;
};

bool read_adc_command(void* opaque, std::uint8_t command, std::uint8_t& value) {
    auto& context = *static_cast<AdcContext*>(opaque);
    // Atomic write-command / repeated-START / read-byte, per TI Figure 58.
    context.last_error = i2c_master_transmit_receive(
        context.device, &command, 1, &value, 1, 100);
    const unsigned reg = (command >> 2) & 3U;
    if (context.last_error != ESP_OK) {
        if (context.first_error == ESP_OK) context.first_error = context.last_error;
        ESP_LOGE(kTag, "ADC R%u read failed: %s", reg,
                 esp_err_to_name(context.last_error));
        return false;
    }
    ESP_LOGI(kTag, "ADC R%u = 0x%02X", reg, value);
    vTaskDelay(1);
    return true;
}

bool write_adc_r0(void* opaque, std::uint8_t value) {
    auto& context = *static_cast<AdcContext*>(opaque);
    const std::uint8_t frame[] = {0x40, value};  // WREG R0, data byte.
    context.last_error = i2c_master_transmit(context.device, frame, sizeof frame, 100);
    if (context.last_error != ESP_OK) {
        if (context.first_error == ESP_OK) context.first_error = context.last_error;
        ESP_LOGE(kTag, "ADC WREG R0=0x%02X failed: %s", value, esp_err_to_name(context.last_error));
        return false;
    }
    ESP_LOGI(kTag, "ADC WREG R0=0x%02X acknowledged", value);
    return true;
}

void check_adc_write_restore(AdcContext& context, Result& result) {
    if (!nmt_bench_diag::adc_write_baseline_ok(result.adc)) {
        ESP_LOGW(kTag, "ADC write/restore SKIPPED: need four valid all-zero baseline registers");
        return;
    }
    // TI 8.5.3.4: an ongoing conversion completes before POWERDOWN takes effect.
    // The accepted R1=0 baseline selects normal 20 SPS; wait 100 ms (>50 ms).
    const std::uint8_t powerdown = 0x02;
    context.last_error = i2c_master_transmit(context.device, &powerdown, 1, 100);
    if (context.last_error != ESP_OK) {
        if (context.first_error == ESP_OK) context.first_error = context.last_error;
        ESP_LOGE(kTag, "ADC POWERDOWN failed: %s; no configuration writes attempted",
                 esp_err_to_name(context.last_error));
        result.error = context.first_error;
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
    ESP_LOGI(kTag, "ADC write/restore: R0 0x00 -> 0x01 (PGA bypass) -> 0x00");
    result.write_restore = nmt_bench_diag::adc_write_restore(
        result.adc, read_adc_command, write_adc_r0, &context);
    result.error = context.first_error;
    if (!result.write_restore.passed() && result.error == ESP_OK) result.error = ESP_FAIL;
    ESP_LOGI(kTag, "ADC write/restore: %s; test read valid=%d value=0x%02X; restore read valid=%d value=0x%02X",
             result.write_restore.passed() ? "PASS" : "FAIL",
             result.write_restore.test_read_ok, result.write_restore.test_value,
             result.write_restore.restore_read_ok, result.write_restore.restored_value);
    if (!result.write_restore.restoration_observed()) {
        ESP_LOGE(kTag, "R0 restoration NOT CONFIRMED. Disconnect PCB DC power; do not proceed.");
    } else {
        ESP_LOGI(kTag, "ADC R0 restoration observed at 0x00; no START command; digipot untouched");
    }
}

void check_adc_registers(i2c_master_bus_handle_t bus, Result& result) {
    if (!nmt_bench_diag::permits_adc_register_check(result.scan) || result.error != ESP_OK) {
        ESP_LOGW(kTag, "ADC RREG SKIPPED: require complete census with ONLY 0x2C and 0x40");
        return;
    }
    result.adc_attempted = true;
    AdcContext context;
    i2c_device_config_t config = {};
    config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    config.device_address = 0x40;
    config.scl_speed_hz = 100000;
    result.error = i2c_master_bus_add_device(bus, &config, &context.device);
    if (result.error != ESP_OK) {
        ESP_LOGE(kTag, "ADC device setup failed: %s", esp_err_to_name(result.error));
        return;
    }
    ESP_LOGI(kTag, "ADC baseline RREG: 0x20, 0x24, 0x28, 0x2C; 100 kHz");
    result.adc = nmt_bench_diag::read_adc_registers(read_adc_command, &context);
    result.error = context.last_error;
    ESP_LOGI(kTag, "ADC register reads %s; %u/4 valid; digipot untouched",
             result.adc.complete ? "COMPLETE" : "INCOMPLETE", result.adc.read_count);
    ESP_LOGW(kTag, "Register values are not a unique chip ID or proof of analog performance.");
    if constexpr (kAdcWriteRestore) {
        if (result.adc.complete && result.error == ESP_OK)
            check_adc_write_restore(context, result);
        else
            ESP_LOGW(kTag, "ADC write/restore SKIPPED after baseline read failure");
    }
    const esp_err_t cleanup = i2c_master_bus_rm_device(context.device);
    if (cleanup != ESP_OK) {
        ESP_LOGW(kTag, "ADC device cleanup failed: %s", esp_err_to_name(cleanup));
        if (result.error == ESP_OK) result.error = cleanup;
    }
}

struct DigipotContext {
    i2c_master_dev_handle_t device = nullptr;
    esp_err_t first_error = ESP_OK;
};

bool write_digipot(void* opaque, std::uint8_t instruction, std::uint8_t data) {
    auto& context = *static_cast<DigipotContext*>(opaque);
    const std::uint8_t frame[] = {instruction, data};
    const esp_err_t error = i2c_master_transmit(context.device, frame, sizeof frame, 100);
    if (error != ESP_OK) {
        if (context.first_error == ESP_OK) context.first_error = error;
        ESP_LOGE(kTag, "AD5241 instruction 0x%02X, data 0x%02X failed: %s",
                 instruction, data, esp_err_to_name(error));
        return false;
    }
    ESP_LOGI(kTag, "AD5241 instruction 0x%02X, data 0x%02X acknowledged", instruction, data);
    vTaskDelay(1);
    return true;
}

bool read_digipot(void* opaque, std::uint8_t& value) {
    auto& context = *static_cast<DigipotContext*>(opaque);
    // AD5241 read has NO register pointer/instruction byte (ADI Figure 5).
    const esp_err_t error = i2c_master_receive(context.device, &value, 1, 100);
    if (error != ESP_OK) {
        if (context.first_error == ESP_OK) context.first_error = error;
        ESP_LOGE(kTag, "AD5241 RDAC read failed: %s", esp_err_to_name(error));
        return false;
    }
    ESP_LOGI(kTag, "AD5241 RDAC read = 0x%02X", value);
    return true;
}

void check_digipot_zero(i2c_master_bus_handle_t bus, Result& result) {
    if (result.error != ESP_OK || !nmt_bench_diag::permits_adc_register_check(result.scan) ||
        !nmt_bench_diag::adc_write_baseline_ok(result.adc)) {
        ESP_LOGW(kTag, "AD5241 zero check SKIPPED: census/baseline/cleanup prerequisite failed");
        return;
    }
    DigipotContext context;
    i2c_device_config_t config = {};
    config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    config.device_address = 0x2C;
    config.scl_speed_hz = 100000;
    result.error = i2c_master_bus_add_device(bus, &config, &context.device);
    if (result.error != ESP_OK) {
        ESP_LOGE(kTag, "AD5241 device setup failed: %s", esp_err_to_name(result.error));
        return;
    }
    ESP_LOGI(kTag, "AD5241 zero-only check at 0x2C; GPIO46/47 remain commanded LOW");
    result.digipot = nmt_bench_diag::digipot_zero_check(write_digipot, read_digipot, &context);
    result.error = context.first_error;
    if (!result.digipot.passed() && result.error == ESP_OK) result.error = ESP_FAIL;
    ESP_LOGI(kTag, "AD5241 zero/readback: %s; read valid=%d value=0x%02X; final SD instruction ACK=%d",
             result.digipot.passed() ? "PASS" : "FAIL", result.digipot.read_valid,
             result.digipot.value, result.digipot.shutdown_instruction_ack);
    ESP_LOGW(kTag, "SD instruction ACK only; shutdown voltage/current NOT verified. No later digipot commands.");
    if (!result.digipot.passed())
        ESP_LOGE(kTag, "Digipot check failed: disconnect PCB DC power; do not enable outputs.");
    const esp_err_t cleanup = i2c_master_bus_rm_device(context.device);
    if (cleanup != ESP_OK) {
        ESP_LOGW(kTag, "AD5241 device cleanup failed: %s", esp_err_to_name(cleanup));
        if (result.error == ESP_OK) result.error = cleanup;
    }
}

void scan_task(void*) {
    Result result;
    ProbeContext context;
    bool owns_bus = false;
    if constexpr (kPcbJumpers) {
        // Display/touch already owns its controller on GPIO7/8. Allocate a
        // different free controller; never reuse/reconfigure the BSP handle.
        i2c_master_bus_config_t config = {};
        config.i2c_port = shield::kShieldI2cPort;  // Port 0; BSP owns port 1.
        config.sda_io_num = kPcbSda;
        config.scl_io_num = kPcbScl;
        config.clk_source = I2C_CLK_SRC_DEFAULT;
        config.glitch_ignore_cnt = 7;
        // The assembled PCB provides external 3.3-kohm host-side pull-ups.
        // Do not hide a disconnected/unpowered host interface with weak pulls.
        config.flags.enable_internal_pullup = false;
        result.error = i2c_new_master_bus(&config, &context.bus);
        if (result.error != ESP_OK) {
            ESP_LOGE(kTag, "PCB I2C bus creation failed: %s; scan skipped (no BSP fallback)",
                     esp_err_to_name(result.error));
            xQueueOverwrite(g_result_queue, &result);
            vTaskDelete(nullptr);
            return;
        }
        owns_bus = true;
        ESP_LOGI(kTag, "PCB bus SDA=28 SCL=29; BSP bus SDA=7 SCL=8 unchanged");
    } else {
        // Borrow only: do not reset, reconfigure, or delete the BSP bus.
        context.bus = bsp_i2c_get_handle();
    }
    if (context.bus == nullptr) {
        result.error = ESP_ERR_INVALID_STATE;
        ESP_LOGE(kTag, "BSP I2C handle unavailable; scan skipped");
    } else {
        ESP_LOGI(kTag, "Address-only scan 0x08..0x77; no register commands");
        result.scan = nmt_bench_diag::scan(probe, &context);
        result.error = context.last_error;
        ESP_LOGI(kTag, "Scan %s; %u attempts, %u ACKs",
                 result.scan.complete ? "complete" : "INCOMPLETE",
                 result.scan.attempted, result.scan.acknowledged);
        if constexpr (kPcbJumpers) {
            ESP_LOGI(kTag, "PCB address responses only; ADC/digipot identity not verified.");
            if (result.scan.complete &&
                (result.scan.addresses[0x40] != nmt_bench_diag::AddressState::Ack ||
                 result.scan.addresses[0x2C] != nmt_bench_diag::AddressState::Ack)) {
                ESP_LOGW(kTag, "Expected PCB address missing (0x40 ADC, 0x2C digipot); check log/wiring/power.");
            }
            if (result.scan.addresses[0x18] == nmt_bench_diag::AddressState::Ack ||
                result.scan.addresses[0x5D] == nmt_bench_diag::AddressState::Ack) {
                ESP_LOGW(kTag, "Onboard-like address on PCB bus; check that GPIO7/8 are not linked to the PCB.");
            }
            if constexpr (kAdcRegisters) check_adc_registers(context.bus, result);
            if constexpr (kDigipotZero) check_digipot_zero(context.bus, result);
            ESP_LOGW(kTag, "Diagnostics stopped; output permission and pulse remain LOW.");
        } else if (result.scan.addresses[0x40] == nmt_bench_diag::AddressState::Ack) {
            ESP_LOGW(kTag, "0x40 already responds on the bare board. A shield ADC "
                          "at 0x40 cannot share these wires without resolving addressing.");
        } else {
            ESP_LOGW(kTag, "No ADC identity or shield-connection approval follows "
                          "from this scan, including a missing 0x40 ACK.");
        }
    }
    if (owns_bus) {
        const esp_err_t cleanup = i2c_del_master_bus(context.bus);
        if (cleanup != ESP_OK) {
            ESP_LOGW(kTag, "PCB bus cleanup failed: %s", esp_err_to_name(cleanup));
            if (result.error == ESP_OK) result.error = cleanup;
        }
    }
    xQueueOverwrite(g_result_queue, &result);
    vTaskDelete(nullptr);
}

const char* address_status(const Result& result, unsigned address) {
    switch (result.scan.addresses[address]) {
        case nmt_bench_diag::AddressState::Ack: return "ACK";
        case nmt_bench_diag::AddressState::Nack: return "NACK";
        default: return "NOT PROBED";
    }
}

// Runs in the LVGL task. The I2C worker never accesses LVGL.
void on_frame(lv_timer_t*) {
    Result result;
    if (xQueueReceive(g_result_queue, &result, 0) != pdTRUE) return;
    char text[640];
    if constexpr (kDigipotZero) {
        const auto& check = result.digipot;
        const char* state = !check.attempted ? "SKIPPED" : (check.passed() ? "PASS" : "FAIL");
        std::snprintf(text, sizeof text,
            "PCB I2C: SDA28 / SCL29\n\n"
            "Scan: %s | ACKs: %u | Error: %s\n"
            "ADC baseline reads: %u/4\n"
            "AD5241 zero/readback: %s\n"
            "RDAC zero: %s\n"
            "Final SD instruction: %s\n\n"
            "GPIO46/47 commanded LOW. No stimulation.\n"
            "Shutdown voltage/current NOT verified.\n"
            "PCB HV is NOT software-switchable.",
            result.scan.complete ? "COMPLETE" : "INCOMPLETE", result.scan.acknowledged,
            esp_err_to_name(result.error), result.adc.read_count, state,
            check.zero_observed() ? "0x00 OBSERVED" : "NOT VERIFIED",
            check.shutdown_instruction_ack ? "ACK ONLY" : "NOT ACKNOWLEDGED");
    } else if constexpr (kAdcWriteRestore) {
        const auto& check = result.write_restore;
        const char* state = !check.attempted ? "SKIPPED" : (check.passed() ? "PASS" : "FAIL");
        const char* restored = !check.attempted ? "NOT ATTEMPTED" :
            (check.restoration_observed() ? "0x00 OBSERVED" : "NOT CONFIRMED - REMOVE PCB DC");
        std::snprintf(text, sizeof text,
            "PCB I2C: SDA28 / SCL29\n\n"
            "Scan: %s | ACKs: %u | Error: %s\n"
            "ADC baseline reads: %u/4\n"
            "ADC R0 write/readback: %s\n"
            "R0 restoration: %s\n\n"
            "No START command or stimulation.\n"
            "GPIO46/47 commanded LOW. Digipot untouched.\n"
            "PCB HV is NOT software-switchable.\n"
            "Save the serial log; analog operation unverified.",
            result.scan.complete ? "COMPLETE" : "INCOMPLETE", result.scan.acknowledged,
            esp_err_to_name(result.error), result.adc.read_count, state, restored);
    } else if constexpr (kAdcRegisters) {
        char regs[4][3];
        for (unsigned reg = 0; reg < 4; ++reg) {
            if (reg < result.adc.read_count)
                std::snprintf(regs[reg], sizeof regs[reg], "%02X", result.adc.values[reg]);
            else
                std::snprintf(regs[reg], sizeof regs[reg], "--");
        }
        const char* status = !result.adc_attempted ? "SKIPPED" :
            (result.adc.complete ? "READ COMPLETE" : "INCOMPLETE");
        std::snprintf(text, sizeof text,
            "PCB BUS: SDA GPIO28 / SCL GPIO29\n\n"
            "Scan: %s | ACKs: %u | Error: %s\n"
            "0x40: %s | 0x2C: %s\n"
            "ADC RREG: %s (%u/4)\n"
            "R0=%s  R1=%s  R2=%s  R3=%s\n\n"
            "Readback alone does not establish identity.\n"
            "GPIO46/47 commanded LOW. No stimulation.\n"
            "No config writes or conversion start.\n"
            "PCB HV is NOT software-switchable.",
            result.scan.complete ? "COMPLETE" : "INCOMPLETE",
            result.scan.acknowledged, esp_err_to_name(result.error),
            address_status(result, 0x40), address_status(result, 0x2C), status,
            result.adc.read_count, regs[0], regs[1], regs[2], regs[3]);
    } else if constexpr (kPcbJumpers) {
        std::snprintf(text, sizeof text,
            "PCB JUMPER BUS: SDA GPIO28 / SCL GPIO29\n\n"
            "Scan: %s | ACKs: %u | Error: %s\n"
            "0x40 (expected ADC): %s\n"
            "0x2C (expected digipot): %s\n\n"
            "ACKs do not establish chip identity.\n"
            "Save the serial log. No register commands.\n\n"
            "GPIO46 / GPIO47 commanded LOW.\n"
            "PCB high voltage is NOT software-switchable.",
            result.scan.complete ? "COMPLETE" : "INCOMPLETE",
            result.scan.acknowledged, esp_err_to_name(result.error),
            address_status(result, 0x40), address_status(result, 0x2C));
    } else {
        std::snprintf(text, sizeof text,
        "REQUIRED SETUP: BARE WAVESHARE BOARD\n\n"
        "Scan: %s | ACKs: %u | Error: %s\n"
        "0x40: %s\n\n"
        "Address responses do not identify an ADC.\n"
        "Save the serial log before connecting the PCB.\n\n"
        "GPIO46 / GPIO47 commanded LOW.\n"
        "No stimulation or PCB register commands.\n"
        "PCB high voltage is NOT software-switchable.",
        result.scan.complete ? "COMPLETE" : "INCOMPLETE",
        result.scan.acknowledged, esp_err_to_name(result.error),
        result.scan.addresses[0x40] == nmt_bench_diag::AddressState::Ack
            ? "ACK - possible ADC address conflict" : "not established; see log");
    }
    lv_label_set_text(g_status, text);
}
}  // namespace

extern "C" void app_main(void) {
    // First application operation, before display, console, or bus work.
    const esp_err_t error = board_controls::initialize_inactive();
    if (error != ESP_OK) {
        ESP_LOGE(kTag, "Inactive GPIO/VO4 initialization failed: %s; stopping",
                 esp_err_to_name(error));
        return;
    }
    ESP_LOGI(kTag, "Mode: REAL_DIAGNOSTICS_NO_STIM / %s",
             kPcbJumpers ? "PCB_JUMPER_SCAN" : "BARE_BOARD_SCAN");
    ESP_LOGI(kTag, "ADC check: %s", kAdcWriteRestore ? "READ_THEN_WRITE_RESTORE" :
             (kAdcRegisters ? "READ_REGISTERS_ONLY" : "OFF (address census only)"));
    ESP_LOGI(kTag, "ADC write/restore: %s", kAdcWriteRestore ? "ON (R0 PGA bypass; POWERDOWN first)" : "OFF");
    ESP_LOGI(kTag, "AD5241 zero check: %s", kDigipotZero ? "ON (zero/read, SD last)" : "OFF");
    ESP_LOGI(kTag, "ESP-IDF %s; reset reason %d", esp_get_idf_version(),
             static_cast<int>(esp_reset_reason()));
    ESP_LOGI(kTag, "GPIO46=PULSE LOW; GPIO47=OUTPUT_ENABLE LOW; BSP I2C SDA=7 SCL=8");
    if constexpr (kPcbJumpers) {
        ESP_LOGW(kTag, "PCB on individual jumpers only; do not mate the full 40-pin headers.");
        ESP_LOGI(kTag, "PCB J1 SDA pin4 <- Waveshare pin16; PCB J1 SCL pin6 <- Waveshare pin20");
    } else {
        ESP_LOGW(kTag, "Run with custom PCB disconnected; USB powers Waveshare only.");
    }

    // Preserve the working display/touch configuration from main.cpp.
    bsp_display_cfg_t cfg = {};
    cfg.lv_adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    cfg.rotation = ESP_LV_ADAPTER_ROTATE_90;
    cfg.tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_TRIPLE_PARTIAL;
    cfg.touch_flags.swap_xy = 1;
    cfg.touch_flags.mirror_x = 1;
    cfg.touch_flags.mirror_y = 0;
    if (bsp_display_start_with_config(&cfg) == nullptr) {
        ESP_LOGE(kTag, "Display/touch initialization failed; scan skipped");
        return;
    }
    g_result_queue = xQueueCreate(1, sizeof(Result));
    if (g_result_queue == nullptr) {
        ESP_LOGE(kTag, "Could not allocate result queue; scan skipped");
        return;
    }
    bsp_display_lock(static_cast<uint32_t>(-1));
    auto* screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x111827), 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(screen, &plex_sans_32, 0);
    auto* title = lv_label_create(screen);
    lv_label_set_text(title, "BENCH DIAGNOSTICS / NO STIMULATION");
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 30, 30);
    g_status = lv_label_create(screen);
    lv_obj_set_width(g_status, 1180);
    lv_obj_align(g_status, LV_ALIGN_TOP_LEFT, 30, 90);
    lv_label_set_text(g_status, kPcbJumpers
        ? "PCB jumper bus GPIO28/29: scanning addresses only..."
        : "PCB must be disconnected. Scanning onboard I2C addresses...");
    auto* touch_button = lv_button_create(screen);
    lv_obj_set_size(touch_button, 350, 70);
    lv_obj_align(touch_button, LV_ALIGN_BOTTOM_LEFT, 30, -20);
    auto* touch_label = lv_label_create(touch_button);
    lv_label_set_text(touch_label, "Touch check: 0");
    lv_obj_center(touch_label);
    lv_obj_add_event_cb(touch_button, on_touch_check, LV_EVENT_CLICKED, touch_label);
    lv_timer_create(on_frame, 100, nullptr);
    bsp_display_unlock();
    bsp_display_backlight_on();
    if (xTaskCreate(scan_task, "nmt_i2c_scan", 4096, nullptr, 3, nullptr) != pdPASS) {
        Result failed;
        failed.error = ESP_ERR_NO_MEM;
        xQueueOverwrite(g_result_queue, &failed);
        ESP_LOGE(kTag, "Could not start scan task");
    }
}
