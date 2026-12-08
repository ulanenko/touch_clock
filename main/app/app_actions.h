#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "app/app_state.h"

typedef enum {
    APP_WIFI_COMMAND_NONE = 0,
    APP_WIFI_COMMAND_SCAN,
    APP_WIFI_COMMAND_CONNECT,
    APP_WIFI_COMMAND_FORGET,
    APP_WIFI_COMMAND_SYNC,
} app_wifi_command_type_t;

typedef enum {
    APP_OTA_COMMAND_NONE = 0,
    APP_OTA_COMMAND_CHECK,
    APP_OTA_COMMAND_INSTALL,
} app_ota_command_type_t;

typedef enum {
    APP_EFFECT_NONE = 0,
    APP_EFFECT_SETTINGS_CHANGED = 1U << 0,
    APP_EFFECT_RUNTIME_CHANGED = 1U << 1,
    APP_EFFECT_UI_REFRESH = 1U << 2,
    APP_EFFECT_BRIGHTNESS_APPLY = 1U << 3,
    APP_EFFECT_AUDIO_RECONCILE = 1U << 4,
    APP_EFFECT_AUDIO_VOLUME = 1U << 5,
    APP_EFFECT_WIFI_COMMAND = 1U << 6,
    APP_EFFECT_CLOCK_SET = 1U << 7,
    APP_EFFECT_BRIGHTNESS_FADE = 1U << 8,
    APP_EFFECT_OTA_COMMAND = 1U << 9,
} app_effect_flags_t;

typedef struct {
    uint32_t effects;
    app_wifi_command_type_t wifi_command;
    app_ota_command_type_t ota_command;
    time_t clock_epoch;
    char wifi_ssid[33];
    char wifi_password[65];
} app_action_result_t;

static inline bool app_action_has_effect(const app_action_result_t *result, app_effect_flags_t effect)
{
    return result != NULL && (result->effects & (uint32_t)effect) != 0;
}

void app_action_result_init(app_action_result_t *result);
app_action_result_t app_action_set_base_brightness(app_state_t *state, uint8_t hw_percent, time_t now);
app_action_result_t app_action_set_runtime_night_brightness_override(app_state_t *state,
                                                                     uint8_t hw_percent,
                                                                     time_t now);
app_action_result_t app_action_set_night_brightness(app_state_t *state, uint8_t hw_percent, time_t now);
app_action_result_t app_action_set_night_sunrise_brightness_enabled(app_state_t *state, bool enabled, time_t now);
/* The sunrise's length (10, 20 or 30 min), brightest (UI percent: 40, 60 or 80), soft chime and
 * wake-up face (0 none, 1..3 Daybreak's theme). */
app_action_result_t app_action_set_night_sunrise_options(app_state_t *state,
                                                         uint8_t minutes,
                                                         uint8_t peak,
                                                         bool chime,
                                                         uint8_t face,
                                                         time_t now);
app_action_result_t app_action_set_ui_click_sound_enabled(app_state_t *state, bool enabled);
app_action_result_t app_action_set_ui_click_volume(app_state_t *state, uint8_t volume);
app_action_result_t app_action_set_language(app_state_t *state, clock_language_t language);
app_action_result_t app_action_set_ui_style(app_state_t *state, clock_ui_style_t style);
app_action_result_t app_action_set_current_face(app_state_t *state, clock_face_id_t face);
app_action_result_t app_action_set_face_theme(app_state_t *state, clock_face_id_t face, uint8_t theme);
app_action_result_t app_action_set_night_face(app_state_t *state, clock_face_id_t face);
app_action_result_t app_action_set_timezone(app_state_t *state, uint8_t timezone_id, time_t now);
app_action_result_t app_action_set_time_sync_mode(app_state_t *state, time_sync_mode_t mode, time_t now);
app_action_result_t app_action_set_manual_time(app_state_t *state, time_t epoch);
app_action_result_t app_action_set_night_mode_enabled(app_state_t *state, bool enabled, time_t now);
/* Night mode on or off now, whatever the schedule says, until the night window next ends. */
app_action_result_t app_action_set_night_now(app_state_t *state, bool night, time_t now);
app_action_result_t app_action_set_night_schedule(app_state_t *state,
                                                  uint8_t start_hour,
                                                  uint8_t start_minute,
                                                  uint8_t end_hour,
                                                  uint8_t end_minute,
                                                  time_t now);
app_action_result_t app_action_save_wifi_credentials(app_state_t *state, const char *ssid, const char *password);
app_action_result_t app_action_forget_wifi(app_state_t *state);
app_action_result_t app_action_request_wifi_scan(app_state_t *state);
app_action_result_t app_action_request_time_sync(app_state_t *state);
app_action_result_t app_action_set_alarm_volume(app_state_t *state, uint8_t volume, time_t now);
app_action_result_t app_action_set_ascending_alarm_enabled(app_state_t *state, bool enabled);
app_action_result_t app_action_set_default_alarm_sound(app_state_t *state, uint8_t sound);
app_action_result_t app_action_set_snooze_minutes(app_state_t *state, uint8_t minutes);
app_action_result_t app_action_set_alarm_enabled(app_state_t *state, uint8_t index, bool enabled, time_t now);
app_action_result_t app_action_save_alarm(app_state_t *state, uint8_t index, const alarm_config_t *alarm, time_t now);
app_action_result_t app_action_delete_alarm(app_state_t *state, uint8_t index, time_t now);
app_action_result_t app_action_alarm_snooze(app_state_t *state, time_t now);
app_action_result_t app_action_alarm_stop(app_state_t *state, time_t now);
app_action_result_t app_action_alarm_test_toggle(app_state_t *state);
app_action_result_t app_action_cancel_next_alarm(app_state_t *state, time_t now);
app_action_result_t app_action_undo_cancel_next_alarm(app_state_t *state, time_t now);
/* Settings › Other › Home Assistant: the switch, broker, port and login, saved together. */
app_action_result_t app_action_set_home_assistant(app_state_t *state, const home_assistant_settings_t *config);
/* A command from Home Assistant, through the same actions as the clock's own controls: snooze
 * (only while ringing), stop (ringing or snoozed), skip next (the banner's cancel), the quick
 * sheet's brightness slider (percent), the face. */
app_action_result_t app_action_home_assistant_command(app_state_t *state,
                                                      const ha_mqtt_command_t *command,
                                                      time_t now);
app_action_result_t app_action_request_ota_check(app_state_t *state);
app_action_result_t app_action_request_ota_install(app_state_t *state);
