#include <string.h>

#include "app/app_actions.h"
#include "domain/alarm_scheduler.h"
#include "domain/brightness_policy.h"
#include "domain/settings_policy.h"
#include "test_support.h"

static app_state_t make_state(void)
{
    app_state_t state;

    memset(&state, 0, sizeof(state));
    settings_policy_set_defaults(&state.settings);
    alarm_scheduler_init(&state.runtime, &state.settings);
    return state;
}

static int test_face_and_wifi_actions(void)
{
    app_state_t state = make_state();
    app_action_result_t result;

    result = app_action_set_current_face(&state, CLOCK_FACE_MATRIX);
    EXPECT_EQ_INT(CLOCK_FACE_MATRIX, state.settings.current_face);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_SETTINGS_CHANGED));
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_UI_REFRESH));
    EXPECT_FALSE(app_action_has_effect(&result, APP_EFFECT_RUNTIME_CHANGED));

    result = app_action_save_wifi_credentials(&state, "Office WiFi", "secret");
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_SETTINGS_CHANGED));
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_WIFI_COMMAND));
    EXPECT_EQ_INT(APP_WIFI_COMMAND_CONNECT, result.wifi_command);
    EXPECT_STR_EQ("Office WiFi", state.settings.wifi.ssid);
    EXPECT_STR_EQ("secret", result.wifi_password);

    result = app_action_set_ui_click_sound_enabled(&state, false);
    EXPECT_FALSE(state.settings.ui_click_sound_enabled);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_SETTINGS_CHANGED));
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_UI_REFRESH));

    result = app_action_set_ui_click_volume(&state, 42);
    EXPECT_EQ_INT(42, state.settings.ui_click_volume);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_SETTINGS_CHANGED));
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_UI_REFRESH));
    return 0;
}

static int test_alarm_enable_delete_and_invalid_save(void)
{
    app_state_t state = make_state();
    app_action_result_t result;
    time_t now = make_utc_time(2026, 3, 12, 6, 0, 0);

    result = app_action_set_alarm_enabled(&state, 0, true, now);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_SETTINGS_CHANGED));
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_RUNTIME_CHANGED));
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_BRIGHTNESS_APPLY));
    EXPECT_EQ_INT(0, state.runtime.next_alarm_index);

    state.settings.alarms[0].math_unlock_enabled = true;
    result = app_action_delete_alarm(&state, 0, now);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_SETTINGS_CHANGED));
    EXPECT_FALSE(state.settings.alarms[0].enabled);
    EXPECT_EQ_INT(ALARM_REPEAT_ONCE, state.settings.alarms[0].repeat_mode);
    EXPECT_EQ_INT(0x7F, state.settings.alarms[0].days_mask);
    EXPECT_FALSE(state.settings.alarms[0].math_unlock_enabled);

    result = app_action_save_alarm(&state, MAX_ALARMS, &state.settings.alarms[0], now);
    EXPECT_FALSE(app_action_has_effect(&result, APP_EFFECT_SETTINGS_CHANGED));
    EXPECT_FALSE(app_action_has_effect(&result, APP_EFFECT_RUNTIME_CHANGED));
    return 0;
}

static int test_cancel_next_and_undo(void)
{
    app_state_t state = make_state();
    app_action_result_t result;
    time_t now = make_utc_time(2026, 3, 12, 7, 0, 0);
    time_t original_epoch;

    state.settings.alarms[0].enabled = true;
    state.settings.alarms[0].hour = 8;
    state.settings.alarms[0].minute = 30;
    state.settings.alarms[0].repeat_mode = ALARM_REPEAT_WEEKLY;
    state.settings.alarms[0].days_mask = (uint8_t)(1U << 5);
    alarm_scheduler_tick(&state.runtime, &state.settings, now);
    original_epoch = state.runtime.next_alarm_epoch;

    result = app_action_cancel_next_alarm(&state, now);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_SETTINGS_CHANGED));
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_RUNTIME_CHANGED));
    EXPECT_TRUE(state.cancel_revert_available);
    EXPECT_TRUE(state.runtime.next_alarm_epoch > original_epoch);

    result = app_action_undo_cancel_next_alarm(&state, now);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_SETTINGS_CHANGED));
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_RUNTIME_CHANGED));
    EXPECT_EQ_INT(original_epoch, state.runtime.next_alarm_epoch);
    EXPECT_FALSE(state.cancel_revert_available);
    return 0;
}

static int test_alarm_stop_fades_brightness(void)
{
    app_state_t state = make_state();
    app_action_result_t result;
    time_t now = make_utc_time(2026, 3, 12, 23, 0, 0);

    state.settings.night_mode.enabled = true;
    state.settings.night_mode.start_hour = 22;
    state.settings.night_mode.start_minute = 0;
    state.settings.night_mode.end_hour = 7;
    state.settings.night_mode.end_minute = 0;
    state.settings.night_mode.brightness = 12;
    alarm_scheduler_tick(&state.runtime, &state.settings, now);
    state.runtime.alarm_ringing = true;
    state.runtime.effective_brightness = 100;

    result = app_action_alarm_stop(&state, now);
    EXPECT_FALSE(state.runtime.alarm_ringing);
    EXPECT_EQ_INT(12, state.runtime.effective_brightness);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_BRIGHTNESS_APPLY));
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_BRIGHTNESS_FADE));
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_AUDIO_RECONCILE));
    return 0;
}

/* The quick Night key: night now outside the window until the morning end, then the
 * schedule again; day now inside the window until the window ends. */
static int test_night_now_overrides_the_schedule(void)
{
    app_state_t state = make_state();
    app_action_result_t result;
    time_t evening = make_utc_time(2026, 3, 12, 19, 40, 0);

    state.settings.night_mode.enabled = true;
    state.settings.night_mode.start_hour = 22;
    state.settings.night_mode.start_minute = 0;
    state.settings.night_mode.end_hour = 7;
    state.settings.night_mode.end_minute = 0;
    state.settings.night_mode.brightness = 12;
    state.settings.base_brightness = 100;
    alarm_scheduler_tick(&state.runtime, &state.settings, evening);
    EXPECT_FALSE(state.runtime.in_night_mode);

    result = app_action_set_night_now(&state, true, evening);
    EXPECT_TRUE(state.runtime.in_night_mode);
    EXPECT_EQ_INT(12, state.runtime.effective_brightness);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_BRIGHTNESS_APPLY));

    /* Still night through the scheduled window, and back to the schedule at 07:00. */
    alarm_scheduler_tick(&state.runtime, &state.settings, make_utc_time(2026, 3, 13, 2, 0, 0));
    EXPECT_TRUE(state.runtime.in_night_mode);
    alarm_scheduler_tick(&state.runtime, &state.settings, make_utc_time(2026, 3, 13, 7, 0, 0));
    EXPECT_FALSE(state.runtime.in_night_mode);
    EXPECT_EQ_INT(0, state.runtime.night_now);

    /* Day now inside the window: full brightness, the override dropped, night again at 22:00. */
    alarm_scheduler_tick(&state.runtime, &state.settings, make_utc_time(2026, 3, 13, 23, 0, 0));
    EXPECT_TRUE(state.runtime.in_night_mode);
    state.runtime.night_brightness_override_active = true;
    state.runtime.night_brightness_override = 80;
    app_action_set_night_now(&state, false, make_utc_time(2026, 3, 13, 23, 0, 0));
    EXPECT_FALSE(state.runtime.in_night_mode);
    EXPECT_EQ_INT(100, state.runtime.effective_brightness);
    EXPECT_FALSE(state.runtime.night_brightness_override_active);
    alarm_scheduler_tick(&state.runtime, &state.settings, make_utc_time(2026, 3, 14, 6, 59, 0));
    EXPECT_FALSE(state.runtime.in_night_mode);
    alarm_scheduler_tick(&state.runtime, &state.settings, make_utc_time(2026, 3, 14, 22, 0, 0));
    EXPECT_TRUE(state.runtime.in_night_mode);
    EXPECT_EQ_INT(12, brightness_policy_get_target(&state.runtime, &state.settings, make_utc_time(2026, 3, 14, 22, 0, 0)));
    return 0;
}

static int test_home_assistant_settings(void)
{
    app_state_t state = make_state();
    home_assistant_settings_t config = state.settings.home_assistant;
    app_action_result_t result;

    EXPECT_FALSE(config.enabled);
    config.enabled = true;
    result = app_action_set_home_assistant(&state, &config);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_SETTINGS_CHANGED));
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_UI_REFRESH));
    EXPECT_EQ_INT(HOME_ASSISTANT_STATUS_NO_BROKER, state.runtime.home_assistant_status);

    snprintf(config.host, sizeof(config.host), "192.0.2.10");
    config.port = 0;
    result = app_action_set_home_assistant(&state, &config);
    EXPECT_EQ_INT(HOME_ASSISTANT_DEFAULT_PORT, state.settings.home_assistant.port);
    EXPECT_STR_EQ("192.0.2.10", state.settings.home_assistant.host);
    EXPECT_EQ_INT(HOME_ASSISTANT_STATUS_CONNECTING, state.runtime.home_assistant_status);

    /* The same again changes nothing (no save, no reconnect). */
    config = state.settings.home_assistant;
    result = app_action_set_home_assistant(&state, &config);
    EXPECT_EQ_INT(0, result.effects);

    config.enabled = false;
    result = app_action_set_home_assistant(&state, &config);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_SETTINGS_CHANGED));
    EXPECT_EQ_INT(HOME_ASSISTANT_STATUS_OFF, state.runtime.home_assistant_status);
    EXPECT_STR_EQ("192.0.2.10", state.settings.home_assistant.host); /* kept for next time */
    return 0;
}

static int test_home_assistant_commands(void)
{
    app_state_t state = make_state();
    app_action_result_t result;
    ha_mqtt_command_t command = {0};
    time_t now = make_utc_time(2026, 3, 12, 7, 0, 0);

    state.settings.alarms[0].enabled = true;
    state.settings.alarms[0].hour = 8;
    state.settings.alarms[0].minute = 30;
    state.settings.alarms[0].repeat_mode = ALARM_REPEAT_WEEKLY;
    state.settings.alarms[0].days_mask = 0x7F;
    alarm_scheduler_tick(&state.runtime, &state.settings, now);

    /* Snooze and stop do nothing while nothing rings. */
    command.type = HA_MQTT_COMMAND_SNOOZE;
    result = app_action_home_assistant_command(&state, &command, now);
    EXPECT_EQ_INT(0, result.effects);
    EXPECT_FALSE(state.runtime.snooze_active);
    command.type = HA_MQTT_COMMAND_STOP_ALARM;
    result = app_action_home_assistant_command(&state, &command, now);
    EXPECT_EQ_INT(0, result.effects);

    /* Ringing: snooze, then stop the snooze. */
    state.runtime.alarm_ringing = true;
    command.type = HA_MQTT_COMMAND_SNOOZE;
    result = app_action_home_assistant_command(&state, &command, now);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_AUDIO_RECONCILE));
    EXPECT_FALSE(state.runtime.alarm_ringing);
    EXPECT_TRUE(state.runtime.snooze_active);
    command.type = HA_MQTT_COMMAND_STOP_ALARM;
    result = app_action_home_assistant_command(&state, &command, now);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_AUDIO_RECONCILE));
    EXPECT_FALSE(state.runtime.snooze_active);

    /* Skip next: the banner's cancel, counted for the "skipped" event. */
    EXPECT_EQ_INT(0, state.alarm_skips);
    command.type = HA_MQTT_COMMAND_SKIP_NEXT_ALARM;
    result = app_action_home_assistant_command(&state, &command, now);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_SETTINGS_CHANGED));
    EXPECT_EQ_INT(1, state.alarm_skips);
    EXPECT_EQ_INT(0, state.settings.skipped_alarm_index);

    /* Brightness: the day level by day, tonight's override at night. */
    command.type = HA_MQTT_COMMAND_BRIGHTNESS;
    command.value = 40;
    result = app_action_home_assistant_command(&state, &command, now);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_BRIGHTNESS_APPLY));
    EXPECT_EQ_INT(brightness_policy_ui_to_hw(40), state.settings.base_brightness);
    state.settings.night_mode.enabled = true;
    state.settings.night_mode.start_hour = 6;
    state.settings.night_mode.end_hour = 8;
    alarm_scheduler_tick(&state.runtime, &state.settings, now);
    EXPECT_TRUE(state.runtime.in_night_mode);
    command.value = 5;
    result = app_action_home_assistant_command(&state, &command, now);
    EXPECT_EQ_INT(brightness_policy_ui_to_hw(40), state.settings.base_brightness);
    EXPECT_TRUE(state.runtime.night_brightness_override_active);
    EXPECT_EQ_INT(brightness_policy_ui_to_hw(5), state.runtime.night_brightness_override);

    /* Face: an enabled one only. */
    command.type = HA_MQTT_COMMAND_FACE;
    command.value = CLOCK_FACE_FILAMENT;
    result = app_action_home_assistant_command(&state, &command, now);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_SETTINGS_CHANGED));
    EXPECT_EQ_INT(CLOCK_FACE_FILAMENT, state.settings.current_face);
    command.value = CLOCK_FACE_SLAVA;
    result = app_action_home_assistant_command(&state, &command, now);
    EXPECT_EQ_INT(0, result.effects);
    command.value = 200;
    result = app_action_home_assistant_command(&state, &command, now);
    EXPECT_EQ_INT(0, result.effects);
    EXPECT_EQ_INT(CLOCK_FACE_FILAMENT, state.settings.current_face);
    return 0;
}

int main(void)
{
    int status;

    test_use_utc();

    status = test_face_and_wifi_actions();
    if (status != 0) {
        return status;
    }

    status = test_night_now_overrides_the_schedule();
    if (status != 0) {
        return status;
    }

    status = test_alarm_enable_delete_and_invalid_save();
    if (status != 0) {
        return status;
    }

    status = test_cancel_next_and_undo();
    if (status != 0) {
        return status;
    }

    status = test_home_assistant_settings();
    if (status != 0) {
        return status;
    }

    status = test_home_assistant_commands();
    if (status != 0) {
        return status;
    }

    return test_alarm_stop_fades_brightness();
}
