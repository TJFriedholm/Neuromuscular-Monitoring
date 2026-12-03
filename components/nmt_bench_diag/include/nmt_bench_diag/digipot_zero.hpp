// AD5241 Rev. F, Table 3 and Figures 4/5. Hardware SHDN must stay asserted.
#pragma once

#include <cstdint>

namespace nmt_bench_diag {

struct DigipotZeroReport {
    bool attempted = false;
    bool zero_write_ack = false;
    bool read_valid = false;
    std::uint8_t value = 0;
    bool shutdown_instruction_ack = false;
    bool zero_observed() const { return read_valid && value == 0; }
    bool passed() const {
        return attempted && zero_write_ack && zero_observed() && shutdown_instruction_ack;
    }
};

using WriteDigipot = bool (*)(void*, std::uint8_t instruction, std::uint8_t data);
using ReadDigipot = bool (*)(void*, std::uint8_t& value);

// Only zero data is written. Never restore a possibly nonzero power-up value.
// Caller keeps pulse and output-permission GPIOs LOW throughout the check.
inline DigipotZeroReport digipot_zero_check(WriteDigipot write, ReadDigipot read,
        void* context) {
    DigipotZeroReport result;
    if (write == nullptr || read == nullptr) return result;
    result.attempted = true;
    // A/B=0, RS=0, SD=0, O1=O2=0, don't-care bits=0; RDAC data=0.
    result.zero_write_ack = write(context, 0x00, 0x00);
    if (result.zero_write_ack) result.read_valid = read(context, result.value);
    // Always attempt zero+SD after the initial write attempt, including errors.
    // A later command may cancel software shutdown: NO read/probe follows this.
    result.shutdown_instruction_ack = write(context, 0x20, 0x00);
    return result;  // ACK is not electrical shutdown verification.
}

}  // namespace nmt_bench_diag
