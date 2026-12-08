#pragma once

#include <stdint.h>
#include <time.h>

#include "domain/app_settings_types.h"

uint8_t brightness_policy_get_target(const app_runtime_state_t *runtime,
                                     const app_settings_t *settings,
                                     time_t now);
/* The sunrise's backlight (per mille of full) p (0..1000) of the way through it. */
uint16_t brightness_policy_sunrise_permille(const app_runtime_state_t *runtime,
                                           const app_settings_t *settings,
                                           uint32_t p);
/* The same, finer (per mille of full): the sunrise rises in steps a percent would show. */
uint16_t brightness_policy_get_target_permille(const app_runtime_state_t *runtime,
                                               const app_settings_t *settings,
                                               time_t now);
/* The level the quick sheet's brightness slider shows and sets (hardware percent): the night
 * brightness (or tonight's override of it) in night mode, the day brightness otherwise. */
uint8_t brightness_policy_slider_hw(const app_runtime_state_t *runtime, const app_settings_t *settings);
uint8_t brightness_policy_ui_to_hw(uint8_t ui_percent);
uint8_t brightness_policy_hw_to_ui(uint8_t hw_percent);
