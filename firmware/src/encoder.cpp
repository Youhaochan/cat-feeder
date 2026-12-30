#include "encoder.h"
#include "pins.h"
#include <driver/pcnt.h>

namespace {
constexpr pcnt_unit_t kUnit = PCNT_UNIT_0;
constexpr uint16_t kFilterCycles = 160; // 2 us at the 80 MHz APB clock.
}

bool Encoder::begin() {
    pcnt_config_t config{};
    config.unit = kUnit;
    config.channel = PCNT_CHANNEL_0;
    config.pulse_gpio_num = ENCODER_A;
    config.ctrl_gpio_num = ENCODER_B;
    config.lctrl_mode = PCNT_MODE_KEEP;
    config.hctrl_mode = PCNT_MODE_REVERSE;
    config.pos_mode = PCNT_COUNT_INC;
    config.neg_mode = PCNT_COUNT_DEC;
    config.counter_h_lim = kCounterLimit;
    config.counter_l_lim = -kCounterLimit;
    if (pcnt_unit_config(&config) != ESP_OK || pcnt_counter_pause(kUnit) != ESP_OK) return false;

    // The other channel counts the two B edges with the opposite polarity.
    config.channel = PCNT_CHANNEL_1;
    config.pulse_gpio_num = ENCODER_B;
    config.ctrl_gpio_num = ENCODER_A;
    config.pos_mode = PCNT_COUNT_DEC;
    config.neg_mode = PCNT_COUNT_INC;
    return pcnt_unit_config(&config) == ESP_OK &&
           pcnt_set_filter_value(kUnit, kFilterCycles) == ESP_OK &&
           pcnt_filter_enable(kUnit) == ESP_OK &&
           pcnt_counter_clear(kUnit) == ESP_OK &&
           pcnt_counter_resume(kUnit) == ESP_OK && rebase();
}

bool Encoder::rebase() { return pcnt_get_counter_value(kUnit, &previous_) == ESP_OK; }

bool Encoder::readDelta(int32_t& delta) {
    int16_t raw;
    if (pcnt_get_counter_value(kUnit, &raw) != ESP_OK) return false;
    delta = countDelta(previous_, raw);
    previous_ = raw;
    return true;
}
