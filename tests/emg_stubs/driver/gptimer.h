#pragma once
#include <cstdint>
#include "esp_err.h"
using gptimer_handle_t=void*;
struct gptimer_alarm_event_data_t {};
constexpr int GPTIMER_CLK_SRC_DEFAULT=0,GPTIMER_COUNT_UP=0;
struct gptimer_config_t {int clk_src;int direction;unsigned resolution_hz;};
struct gptimer_event_callbacks_t {bool (*on_alarm)(gptimer_handle_t,const gptimer_alarm_event_data_t*,void*);};
struct gptimer_alarm_config_t {std::uint64_t alarm_count,reload_count;struct {bool auto_reload_on_alarm;} flags;};
esp_err_t gptimer_new_timer(const gptimer_config_t*,gptimer_handle_t*);
esp_err_t gptimer_register_event_callbacks(gptimer_handle_t,const gptimer_event_callbacks_t*,void*);
esp_err_t gptimer_set_alarm_action(gptimer_handle_t,const gptimer_alarm_config_t*);
esp_err_t gptimer_enable(gptimer_handle_t);
esp_err_t gptimer_start(gptimer_handle_t);
esp_err_t gptimer_stop(gptimer_handle_t);
esp_err_t gptimer_disable(gptimer_handle_t);
esp_err_t gptimer_del_timer(gptimer_handle_t);
