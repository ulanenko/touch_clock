#include "app/app_actions.h"

#include <stdio.h>
#include <string.h>

#include "domain/alarm_scheduler.h"
#include "domain/brightness_policy.h"
#include "domain/face_catalog.h"
#include "domain/settings_policy.h"
#include "domain/timezone_rules.h"

static void add_effect(app_action_result_t *result, app_effect_flags_t effect)
{
    result->effects |= (uint32_t)effect;
}

static void emit_settings_changed(app_action_result_t *result)
{
    add_effect(result, APP_EFFECT_SETTINGS_CHANGED);
    add_effect(result, APP_EFFECT_UI_REFRESH);
}

static void emit_runtime_changed(app_action_result_t *result)
{
    add_effect(result, APP_EFFECT_RUNTIME_CHANGED);
    add_effect(result, APP_EFFECT_UI_REFRESH);
}

static void recompute_runtime_state(app_state_t *state, app_action_result_t *result, time_t now)
{
    if (alarm_scheduler_tick(&state->runtime, &state->settings, now)) {
        emit_settings_changed(result);
    }

    state->runtime.effective_brightness =
        brightness_policy_get_target(&state->runtime, &state->settings, now);
}

static void refresh_runtime_after_settings_change(app_state_t *state, app_action_result_t *result, time_t now)
{
    recompute_runtime_state(state, result, now);
    emit_settings_changed(result);
    emit_runtime_changed(result);
    add_effect(result, APP_EFFECT_BRIGHTNESS_APPLY);
}

static void refresh_runtime_after_runtime_change(app_state_t *state, app_action_result_t *result, time_t now)
{
    recompute_runtime_state(state, result, now);
    emit_runtime_changed(result);
    add_effect(result, APP_EFFECT_BRIGHTNESS_APPLY);
}

static void clear_cancel_revert_state(app_state_t *state)
{
    state->cancel_revert_available = false;
    state->cancel_revert_alarm_index = -1;
    state->cancel_revert_alarm_epoch = 0;
    state->cancel_revert_was_one_time = false;
    state->cancel_revert_was_enabled = false;
}

static void clear_cancelled_occurrence_for_alarm(app_state_t *state, uint8_t alarm_index)
{
    if (alarm_index >= MAX_ALARMS) {
        return;
    }

    if (state->settings.skipped_alarm_index == (int8_t)alarm_index) {
        state->settings.skipped_alarm_index = -1;
        state->settings.skipped_alarm_epoch = 0;
    }

    if (state->cancel_revert_available && state->cancel_revert_alarm_index == (int8_t)alarm_index) {
        clear_cancel_revert_state(state);
    }
}

static void set_wifi_command(app_action_result_t *result, app_wifi_command_type_t command)
{
    add_effect(result, APP_EFFECT_WIFI_COMMAND);
    result->wifi_command = command;
}

static void set_ota_command(app_action_result_t *result, app_ota_command_type_t command)
{
    add_effect(result, APP_EFFECT_OTA_COMMAND);
    result->ota_command = command;
}

void app_action_result_init(app_action_result_t *result)
{
    memset(result, 0, sizeof(*result));
}

app_action_result_t app_action_set_base_brightness(app_state_t *state, uint8_t hw_percent, time_t now)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (state->settings.base_brightness == hw_percent) {
        return result;
    }

    state->settings.base_brightness = hw_percent;
    settings_policy_sanitize(&state->settings);
    recompute_runtime_state(state, &result, now);
    emit_settings_changed(&result);
    emit_runtime_changed(&result);
    add_effect(&result, APP_EFFECT_BRIGHTNESS_APPLY);
    return result;
}

app_action_result_t app_action_set_runtime_night_brightness_override(app_state_t *state,
                                                                     uint8_t hw_percent,
                                                                     time_t now)
{
    app_action_result_t result;

    app_action_result_init(&result);
    state->runtime.night_brightness_override = hw_percent;
    state->runtime.night_brightness_override_active =
        (hw_percent != state->settings.night_mode.brightness);
    if (!state->runtime.night_brightness_override_active) {
        state->runtime.night_brightness_override = state->settings.night_mode.brightness;
    }
    refresh_runtime_after_runtime_change(state, &result, now);
    return result;
}

app_action_result_t app_action_set_night_brightness(app_state_t *state, uint8_t hw_percent, time_t now)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (state->settings.night_mode.brightness == hw_percent) {
        return result;
    }

    state->settings.night_mode.brightness = hw_percent;
    settings_policy_sanitize(&state->settings);
    if (state->runtime.night_brightness_override_active) {
        state->runtime.night_brightness_override = hw_percent;
    }
    recompute_runtime_state(state, &result, now);
    emit_settings_changed(&result);
    emit_runtime_changed(&result);
    if (state->runtime.in_night_mode) {
        add_effect(&result, APP_EFFECT_BRIGHTNESS_APPLY);
    }
    return result;
}

app_action_result_t app_action_set_night_sunrise_brightness_enabled(app_state_t *state, bool enabled, time_t now)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (state->settings.night_mode.sunrise_brightness_enabled == enabled) {
        return result;
    }

    state->settings.night_mode.sunrise_brightness_enabled = enabled;
    settings_policy_sanitize(&state->settings);
    refresh_runtime_after_settings_change(state, &result, now);
    return result;
}

app_action_result_t app_action_set_night_sunrise_options(app_state_t *state,
                                                         uint8_t minutes,
                                                         uint8_t peak,
                                                         bool chime,
                                                         uint8_t face,
                                                         time_t now)
{
    app_action_result_t result;
    night_mode_config_t *nm = &state->settings.night_mode;

    app_action_result_init(&result);
    chime = chime ? true : false;
    if (nm->sunrise_minutes == minutes && nm->sunrise_peak == peak && nm->sunrise_chime == chime &&
        nm->sunrise_face == face) {
        return result;
    }
    nm->sunrise_minutes = minutes;
    nm->sunrise_peak = peak;
    nm->sunrise_chime = chime;
    nm->sunrise_face = face;
    settings_policy_sanitize(&state->settings);
    refresh_runtime_after_settings_change(state, &result, now);
    return result;
}

app_action_result_t app_action_set_ui_click_sound_enabled(app_state_t *state, bool enabled)
{
    app_action_result_t result;

    app_action_result_init(&result);
    enabled = enabled ? true : false;
    if (state->settings.ui_click_sound_enabled == enabled) {
        return result;
    }

    state->settings.ui_click_sound_enabled = enabled;
    emit_settings_changed(&result);
    return result;
}

app_action_result_t app_action_set_ui_click_volume(app_state_t *state, uint8_t volume)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (state->settings.ui_click_volume == volume) {
        return result;
    }

    state->settings.ui_click_volume = volume;
    settings_policy_sanitize(&state->settings);
    emit_settings_changed(&result);
    return result;
}

app_action_result_t app_action_set_language(app_state_t *state, clock_language_t language)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (language >= CLOCK_LANGUAGE_COUNT) {
        language = CLOCK_LANGUAGE_ENGLISH;
    }
    if (state->settings.language == language) {
        return result;
    }

    state->settings.language = language;
    emit_settings_changed(&result);
    return result;
}

app_action_result_t app_action_set_default_alarm_sound(app_state_t *state, uint8_t sound)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (sound >= ALARM_SOUND_COUNT || state->settings.default_alarm_sound == sound) {
        return result;
    }
    state->settings.default_alarm_sound = sound;
    emit_settings_changed(&result);
    return result;
}

app_action_result_t app_action_set_ui_style(app_state_t *state, clock_ui_style_t style)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (style >= CLOCK_UI_STYLE_COUNT) {
        style = CLOCK_UI_STYLE_DEFAULT;
    }
    if (state->settings.ui_style == style) {
        return result;
    }

    state->settings.ui_style = style;
    emit_settings_changed(&result);
    return result;
}

app_action_result_t app_action_set_current_face(app_state_t *state, clock_face_id_t face)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (!face_catalog_is_enabled(face) || state->settings.current_face == face) {
        return result;
    }

    state->settings.current_face = face;
    emit_settings_changed(&result);
    return result;
}

app_action_result_t app_action_set_face_theme(app_state_t *state, clock_face_id_t face, uint8_t theme)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (!face_catalog_is_valid(face) || state->settings.face_themes[face] == theme) {
        return result;
    }

    state->settings.face_themes[face] = theme;
    settings_policy_sanitize(&state->settings);
    emit_settings_changed(&result);
    return result;
}

app_action_result_t app_action_set_night_face(app_state_t *state, clock_face_id_t face)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (!face_catalog_is_enabled(face) || state->settings.night_mode.face == face) {
        return result;
    }

    state->settings.night_mode.face = face;
    emit_settings_changed(&result);
    return result;
}

app_action_result_t app_action_set_timezone(app_state_t *state, uint8_t timezone_id, time_t now)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (state->settings.wifi.timezone_id == timezone_id) {
        return result;
    }

    state->settings.wifi.timezone_id = timezone_id;
    state->settings.wifi.timezone_offset_hours = timezone_legacy_offset_hours(timezone_id);
    settings_policy_sanitize(&state->settings);
    recompute_runtime_state(state, &result, now);
    emit_settings_changed(&result);
    emit_runtime_changed(&result);
    add_effect(&result, APP_EFFECT_BRIGHTNESS_APPLY);
    return result;
}

app_action_result_t app_action_set_time_sync_mode(app_state_t *state, time_sync_mode_t mode, time_t now)
{
    app_action_result_t result;

    app_action_result_init(&result);
    mode = (mode == TIME_SYNC_MODE_MANUAL) ? TIME_SYNC_MODE_MANUAL : TIME_SYNC_MODE_AUTO;
    if (state->settings.wifi.time_sync_mode == mode) {
        return result;
    }

    state->settings.wifi.time_sync_mode = mode;
    recompute_runtime_state(state, &result, now);
    emit_settings_changed(&result);
    emit_runtime_changed(&result);
    if (mode == TIME_SYNC_MODE_AUTO) {
        set_wifi_command(&result, APP_WIFI_COMMAND_SYNC);
    }
    return result;
}

app_action_result_t app_action_set_manual_time(app_state_t *state, time_t epoch)
{
    app_action_result_t result;

    app_action_result_init(&result);
    state->settings.wifi.time_sync_mode = TIME_SYNC_MODE_MANUAL;
    state->settings.last_synced_epoch = epoch;
    state->runtime.time_synced = false;
    result.clock_epoch = epoch;
    add_effect(&result, APP_EFFECT_CLOCK_SET);
    recompute_runtime_state(state, &result, epoch);
    emit_settings_changed(&result);
    emit_runtime_changed(&result);
    return result;
}

app_action_result_t app_action_set_night_mode_enabled(app_state_t *state, bool enabled, time_t now)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (state->settings.night_mode.enabled == enabled) {
        return result;
    }

    state->settings.night_mode.enabled = enabled;
    settings_policy_sanitize(&state->settings);
    refresh_runtime_after_settings_change(state, &result, now);
    return result;
}

app_action_result_t app_action_set_night_now(app_state_t *state, bool night, time_t now)
{
    app_action_result_t result;
    struct tm until_tm;
    time_t until;

    app_action_result_init(&result);
    localtime_r(&now, &until_tm);
    until_tm.tm_hour = state->settings.night_mode.end_hour;
    until_tm.tm_min = state->settings.night_mode.end_minute;
    until_tm.tm_sec = 0;
    until_tm.tm_isdst = -1;
    until = mktime(&until_tm);
    if (until <= now) {
        until_tm.tm_mday += 1;
        until_tm.tm_isdst = -1;
        until = mktime(&until_tm);
    }
    state->runtime.night_now = night ? 1 : -1;
    state->runtime.night_now_until = until;
    refresh_runtime_after_runtime_change(state, &result, now);
    return result;
}

app_action_result_t app_action_set_night_schedule(app_state_t *state,
                                                  uint8_t start_hour,
                                                  uint8_t start_minute,
                                                  uint8_t end_hour,
                                                  uint8_t end_minute,
                                                  time_t now)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (state->settings.night_mode.start_hour == start_hour &&
        state->settings.night_mode.start_minute == start_minute &&
        state->settings.night_mode.end_hour == end_hour &&
        state->settings.night_mode.end_minute == end_minute) {
        return result;
    }

    state->settings.night_mode.start_hour = start_hour;
    state->settings.night_mode.start_minute = start_minute;
    state->settings.night_mode.end_hour = end_hour;
    state->settings.night_mode.end_minute = end_minute;
    settings_policy_sanitize(&state->settings);
    refresh_runtime_after_settings_change(state, &result, now);
    return result;
}

app_action_result_t app_action_save_wifi_credentials(app_state_t *state, const char *ssid, const char *password)
{
    app_action_result_t result;

    app_action_result_init(&result);
    snprintf(state->settings.wifi.ssid, sizeof(state->settings.wifi.ssid), "%s", ssid ? ssid : "");
    snprintf(state->settings.wifi.password, sizeof(state->settings.wifi.password), "%s", password ? password : "");
    emit_settings_changed(&result);
    set_wifi_command(&result, APP_WIFI_COMMAND_CONNECT);
    snprintf(result.wifi_ssid, sizeof(result.wifi_ssid), "%s", state->settings.wifi.ssid);
    snprintf(result.wifi_password, sizeof(result.wifi_password), "%s", state->settings.wifi.password);
    return result;
}

app_action_result_t app_action_forget_wifi(app_state_t *state)
{
    app_action_result_t result;

    app_action_result_init(&result);
    state->settings.wifi.ssid[0] = '\0';
    state->settings.wifi.password[0] = '\0';
    emit_settings_changed(&result);
    set_wifi_command(&result, APP_WIFI_COMMAND_FORGET);
    return result;
}

app_action_result_t app_action_request_wifi_scan(app_state_t *state)
{
    app_action_result_t result;

    (void)state;
    app_action_result_init(&result);
    set_wifi_command(&result, APP_WIFI_COMMAND_SCAN);
    return result;
}

app_action_result_t app_action_request_time_sync(app_state_t *state)
{
    app_action_result_t result;

    (void)state;
    app_action_result_init(&result);
    set_wifi_command(&result, APP_WIFI_COMMAND_SYNC);
    return result;
}

app_action_result_t app_action_set_alarm_volume(app_state_t *state, uint8_t volume, time_t now)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (state->settings.alarm_volume == volume) {
        return result;
    }

    state->settings.alarm_volume = volume;
    settings_policy_sanitize(&state->settings);
    recompute_runtime_state(state, &result, now);
    emit_settings_changed(&result);
    emit_runtime_changed(&result);
    add_effect(&result, APP_EFFECT_AUDIO_VOLUME);
    add_effect(&result, APP_EFFECT_BRIGHTNESS_APPLY);
    return result;
}

app_action_result_t app_action_set_ascending_alarm_enabled(app_state_t *state, bool enabled)
{
    app_action_result_t result;

    app_action_result_init(&result);
    enabled = enabled ? true : false;
    if (state->settings.ascending_alarm_enabled == enabled) {
        return result;
    }

    state->settings.ascending_alarm_enabled = enabled;
    emit_settings_changed(&result);
    add_effect(&result, APP_EFFECT_AUDIO_VOLUME);
    return result;
}

app_action_result_t app_action_set_snooze_minutes(app_state_t *state, uint8_t minutes)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (state->settings.snooze_minutes == minutes) {
        return result;
    }

    state->settings.snooze_minutes = minutes;
    settings_policy_sanitize(&state->settings);
    emit_settings_changed(&result);
    return result;
}

app_action_result_t app_action_set_alarm_enabled(app_state_t *state, uint8_t index, bool enabled, time_t now)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (index >= MAX_ALARMS || state->settings.alarms[index].enabled == enabled) {
        return result;
    }

    state->settings.alarms[index].enabled = enabled;
    clear_cancelled_occurrence_for_alarm(state, index);
    refresh_runtime_after_settings_change(state, &result, now);
    return result;
}

app_action_result_t app_action_save_alarm(app_state_t *state, uint8_t index, const alarm_config_t *alarm, time_t now)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (index >= MAX_ALARMS || alarm == NULL) {
        return result;
    }

    state->settings.alarms[index] = *alarm;
    settings_policy_sanitize(&state->settings);
    clear_cancelled_occurrence_for_alarm(state, index);
    refresh_runtime_after_settings_change(state, &result, now);
    return result;
}

app_action_result_t app_action_delete_alarm(app_state_t *state, uint8_t index, time_t now)
{
    alarm_config_t empty_alarm = {
        .enabled = false,
        .hour = 7,
        .minute = 0,
        .days_mask = 0x7F,
        .repeat_mode = ALARM_REPEAT_ONCE,
        .math_unlock_enabled = false,
        .sound = ALARM_SOUND_MORNING_LIGHT,
    };

    return app_action_save_alarm(state, index, &empty_alarm, now);
}

app_action_result_t app_action_alarm_snooze(app_state_t *state, time_t now)
{
    app_action_result_t result;

    app_action_result_init(&result);
    alarm_scheduler_snooze(&state->runtime, &state->settings, now);
    refresh_runtime_after_runtime_change(state, &result, now);
    add_effect(&result, APP_EFFECT_BRIGHTNESS_FADE);
    add_effect(&result, APP_EFFECT_AUDIO_RECONCILE);
    return result;
}

app_action_result_t app_action_alarm_stop(app_state_t *state, time_t now)
{
    app_action_result_t result;

    app_action_result_init(&result);
    alarm_scheduler_stop(&state->runtime);
    refresh_runtime_after_runtime_change(state, &result, now);
    add_effect(&result, APP_EFFECT_BRIGHTNESS_FADE);
    add_effect(&result, APP_EFFECT_AUDIO_RECONCILE);
    return result;
}

app_action_result_t app_action_alarm_test_toggle(app_state_t *state)
{
    app_action_result_t result;

    app_action_result_init(&result);
    add_effect(&result, APP_EFFECT_AUDIO_RECONCILE);
    add_effect(&result, APP_EFFECT_UI_REFRESH);
    (void)state;
    return result;
}

app_action_result_t app_action_cancel_next_alarm(app_state_t *state, time_t now)
{
    app_action_result_t result;
    int8_t alarm_index = state->runtime.next_alarm_index;
    time_t alarm_epoch = state->runtime.next_alarm_epoch;

    app_action_result_init(&result);
    if (state->runtime.snooze_active) {
        alarm_scheduler_stop(&state->runtime);
        clear_cancel_revert_state(state);
        refresh_runtime_after_settings_change(state, &result, now);
        add_effect(&result, APP_EFFECT_AUDIO_RECONCILE);
        add_effect(&result, APP_EFFECT_BRIGHTNESS_FADE);
        return result;
    }

    if (alarm_index < 0 ||
        alarm_index >= MAX_ALARMS ||
        alarm_epoch <= now ||
        !alarm_scheduler_cancel_next(&state->runtime, &state->settings, now)) {
        return result;
    }

    state->alarm_skips++;
    state->cancel_revert_available = true;
    state->cancel_revert_alarm_index = alarm_index;
    state->cancel_revert_alarm_epoch = alarm_epoch;
    state->cancel_revert_was_one_time =
        (state->settings.alarms[alarm_index].repeat_mode == ALARM_REPEAT_ONCE);
    state->cancel_revert_was_enabled = true;
    recompute_runtime_state(state, &result, now);
    emit_settings_changed(&result);
    emit_runtime_changed(&result);
    add_effect(&result, APP_EFFECT_BRIGHTNESS_APPLY);
    return result;
}

app_action_result_t app_action_undo_cancel_next_alarm(app_state_t *state, time_t now)
{
    app_action_result_t result;

    app_action_result_init(&result);
    if (!state->cancel_revert_available ||
        state->cancel_revert_alarm_index < 0 ||
        state->cancel_revert_alarm_index >= MAX_ALARMS) {
        return result;
    }

    if (state->cancel_revert_was_one_time) {
        state->settings.alarms[state->cancel_revert_alarm_index].enabled = state->cancel_revert_was_enabled;
    } else if (state->settings.skipped_alarm_index == state->cancel_revert_alarm_index &&
               state->settings.skipped_alarm_epoch == state->cancel_revert_alarm_epoch) {
        state->settings.skipped_alarm_index = -1;
        state->settings.skipped_alarm_epoch = 0;
    }

    state->runtime.next_alarm_epoch = state->cancel_revert_alarm_epoch;
    state->runtime.next_alarm_index = state->cancel_revert_alarm_index;
    clear_cancel_revert_state(state);
    recompute_runtime_state(state, &result, now);
    emit_settings_changed(&result);
    emit_runtime_changed(&result);
    add_effect(&result, APP_EFFECT_BRIGHTNESS_APPLY);
    return result;
}

app_action_result_t app_action_set_home_assistant(app_state_t *state, const home_assistant_settings_t *config)
{
    app_action_result_t result;
    home_assistant_settings_t next = *config;
    char uri[HA_MQTT_URI_MAX];

    app_action_result_init(&result);
    next.host[sizeof(next.host) - 1] = '\0';
    next.username[sizeof(next.username) - 1] = '\0';
    next.password[sizeof(next.password) - 1] = '\0';
    if (next.port == 0) {
        next.port = HOME_ASSISTANT_DEFAULT_PORT;
    }
    if (next.enabled == state->settings.home_assistant.enabled && next.port == state->settings.home_assistant.port &&
        strcmp(next.host, state->settings.home_assistant.host) == 0 &&
        strcmp(next.username, state->settings.home_assistant.username) == 0 &&
        strcmp(next.password, state->settings.home_assistant.password) == 0) {
        return result;
    }
    state->settings.home_assistant = next;
    /* Shown at once; the client's own status follows on the next tick. */
    if (!next.enabled) {
        state->runtime.home_assistant_status = HOME_ASSISTANT_STATUS_OFF;
    } else if (!ha_mqtt_broker_uri(&next, uri, sizeof(uri))) {
        state->runtime.home_assistant_status = HOME_ASSISTANT_STATUS_NO_BROKER;
    } else {
        state->runtime.home_assistant_status = HOME_ASSISTANT_STATUS_CONNECTING;
    }
    emit_settings_changed(&result);
    emit_runtime_changed(&result);
    return result;
}

app_action_result_t app_action_home_assistant_command(app_state_t *state,
                                                      const ha_mqtt_command_t *command,
                                                      time_t now)
{
    app_action_result_t result;
    uint8_t hw;

    app_action_result_init(&result);
    if (command == NULL) {
        return result;
    }
    switch (command->type) {
    case HA_MQTT_COMMAND_SNOOZE:
        /* A snooze with nothing ringing would ring in ten minutes. */
        return state->runtime.alarm_ringing ? app_action_alarm_snooze(state, now) : result;
    case HA_MQTT_COMMAND_STOP_ALARM:
        return state->runtime.alarm_ringing || state->runtime.snooze_active ? app_action_alarm_stop(state, now)
                                                                            : result;
    case HA_MQTT_COMMAND_SKIP_NEXT_ALARM:
        return app_action_cancel_next_alarm(state, now);
    case HA_MQTT_COMMAND_BRIGHTNESS:
        /* As the quick sheet's slider (ui_brightness.c): tonight's level in night mode (until
         * the night ends), the day brightness otherwise. A sunrise or a ringing alarm still
         * overrides either, as on the clock. */
        hw = brightness_policy_ui_to_hw(command->value);
        return state->runtime.in_night_mode ? app_action_set_runtime_night_brightness_override(state, hw, now)
                                            : app_action_set_base_brightness(state, hw, now);
    case HA_MQTT_COMMAND_FACE:
        if (!face_catalog_is_enabled((clock_face_id_t)command->value)) {
            return result;
        }
        return app_action_set_current_face(state, (clock_face_id_t)command->value);
    case HA_MQTT_COMMAND_NONE:
    default:
        return result;
    }
}

app_action_result_t app_action_request_ota_check(app_state_t *state)
{
    app_action_result_t result;

    app_action_result_init(&result);
    (void)state;
    set_ota_command(&result, APP_OTA_COMMAND_CHECK);
    add_effect(&result, APP_EFFECT_UI_REFRESH);
    return result;
}

app_action_result_t app_action_request_ota_install(app_state_t *state)
{
    app_action_result_t result;

    app_action_result_init(&result);
    (void)state;
    set_ota_command(&result, APP_OTA_COMMAND_INSTALL);
    add_effect(&result, APP_EFFECT_UI_REFRESH);
    return result;
}
