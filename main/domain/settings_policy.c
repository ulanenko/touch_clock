#include "domain/settings_policy.h"

#include <string.h>

#include "domain/face_catalog.h"
#include "domain/timezone_rules.h"

static clock_face_id_t default_night_face(void)
{
    return face_catalog_default_face();
}

/* A bool loaded from flash (a u8 key, a blob) can hold any byte, and `b ? true : false` reads
 * it as the compiler likes; the byte itself is what was saved. */
static void bool_sanitize(bool *b)
{
    uint8_t raw;

    memcpy(&raw, b, sizeof(raw));
    *b = raw != 0;
}

void settings_policy_sanitize(app_settings_t *settings)
{
    if (settings->base_brightness > DISPLAY_BRIGHTNESS_MAX_PERCENT) {
        settings->base_brightness = 50;
    }

    if (settings->alarm_volume > 100) {
        settings->alarm_volume = 70;
    }
    bool_sanitize(&settings->ui_click_sound_enabled);
    if (settings->ui_click_volume > 100) {
        settings->ui_click_volume = 70;
    }
    if (settings->language >= CLOCK_LANGUAGE_COUNT) {
        settings->language = CLOCK_LANGUAGE_ENGLISH;
    }
    if (settings->default_alarm_sound >= ALARM_SOUND_COUNT) {
        settings->default_alarm_sound = ALARM_SOUND_MORNING_LIGHT;
    }
    if (settings->ui_style >= CLOCK_UI_STYLE_COUNT) {
        settings->ui_style = CLOCK_UI_STYLE_DEFAULT;
    }
    bool_sanitize(&settings->ascending_alarm_enabled);

    if (settings->snooze_minutes < 1 || settings->snooze_minutes > 60) {
        settings->snooze_minutes = 10;
    }

    if (!face_catalog_is_valid(settings->current_face)) {
        settings->current_face = face_catalog_default_face();
    }
    if (!face_catalog_is_enabled(settings->current_face)) {
        settings->current_face = face_catalog_first_enabled();
    }
    for (size_t i = 0; i < CLOCK_FACE_COUNT; ++i) {
        if (settings->face_themes[i] >= CLOCK_FACE_THEME_COUNT) {
            settings->face_themes[i] = 0;
        }
    }

    if (!face_catalog_is_valid(settings->night_mode.face)) {
        settings->night_mode.face = default_night_face();
    }
    if (!face_catalog_is_enabled(settings->night_mode.face)) {
        settings->night_mode.face = face_catalog_first_enabled();
    }

    if (settings->night_mode.brightness > DISPLAY_BRIGHTNESS_MAX_PERCENT) {
        settings->night_mode.brightness = 0;
    }
    bool_sanitize(&settings->night_mode.enabled);
    bool_sanitize(&settings->night_mode.sunrise_brightness_enabled);
    if (settings->night_mode.sunrise_minutes != 10 && settings->night_mode.sunrise_minutes != 20 &&
        settings->night_mode.sunrise_minutes != 30) {
        settings->night_mode.sunrise_minutes = 20;
    }
    if (settings->night_mode.sunrise_peak != 40 && settings->night_mode.sunrise_peak != 60 &&
        settings->night_mode.sunrise_peak != 80) {
        settings->night_mode.sunrise_peak = 60;
    }
    bool_sanitize(&settings->night_mode.sunrise_chime);
    if (settings->night_mode.sunrise_face > 3) {
        settings->night_mode.sunrise_face = 1;
    }
    if (settings->night_mode.start_hour > 23) {
        settings->night_mode.start_hour = 22;
    }
    if (settings->night_mode.start_minute > 59) {
        settings->night_mode.start_minute = 0;
    }
    if (settings->night_mode.end_hour > 23) {
        settings->night_mode.end_hour = 7;
    }
    if (settings->night_mode.end_minute > 59) {
        settings->night_mode.end_minute = 0;
    }

    if (settings->wifi.timezone_offset_hours < -12 || settings->wifi.timezone_offset_hours > 14) {
        settings->wifi.timezone_offset_hours = 0;
    }
    if (!timezone_id_is_valid(settings->wifi.timezone_id)) {
        settings->wifi.timezone_id =
            timezone_id_from_legacy_offset(settings->wifi.timezone_offset_hours);
    }
    settings->wifi.timezone_offset_hours =
        timezone_legacy_offset_hours(settings->wifi.timezone_id);
    if (settings->wifi.time_sync_mode != TIME_SYNC_MODE_MANUAL) {
        settings->wifi.time_sync_mode = TIME_SYNC_MODE_AUTO;
    }

    for (size_t i = 0; i < MAX_ALARMS; ++i) {
        if (settings->alarms[i].hour > 23) {
            settings->alarms[i].hour = 7;
        }
        if (settings->alarms[i].minute > 59) {
            settings->alarms[i].minute = 0;
        }
        if (settings->alarms[i].repeat_mode > ALARM_REPEAT_ONCE) {
            settings->alarms[i].repeat_mode = ALARM_REPEAT_WEEKLY;
        }
        if (settings->alarms[i].days_mask == 0) {
            settings->alarms[i].days_mask = 0x7F;
        }
        bool_sanitize(&settings->alarms[i].enabled);
        bool_sanitize(&settings->alarms[i].math_unlock_enabled);
        if (settings->alarms[i].sound >= ALARM_SOUND_COUNT) {
            settings->alarms[i].sound = ALARM_SOUND_MORNING_LIGHT;
        }
    }

    if (settings->skipped_alarm_index < -1 || settings->skipped_alarm_index >= MAX_ALARMS) {
        settings->skipped_alarm_index = -1;
        settings->skipped_alarm_epoch = 0;
    }

    bool_sanitize(&settings->home_assistant.enabled);
    if (settings->home_assistant.port == 0) {
        settings->home_assistant.port = HOME_ASSISTANT_DEFAULT_PORT;
    }
    settings->home_assistant.host[sizeof(settings->home_assistant.host) - 1] = '\0';
    settings->home_assistant.username[sizeof(settings->home_assistant.username) - 1] = '\0';
    settings->home_assistant.password[sizeof(settings->home_assistant.password) - 1] = '\0';
}

void settings_policy_set_defaults(app_settings_t *settings)
{
    memset(settings, 0, sizeof(*settings));
    settings->base_brightness = 50;
    settings->alarm_volume = 70;
    settings->ui_click_sound_enabled = true;
    settings->ui_click_volume = 70;
    settings->language = CLOCK_LANGUAGE_ENGLISH;
    settings->ui_style = CLOCK_UI_STYLE_DEFAULT;
    settings->ascending_alarm_enabled = false;
    settings->snooze_minutes = 10;
    settings->current_face = face_catalog_default_face();
    settings->wifi.timezone_offset_hours = 0;
    settings->wifi.timezone_id = CLOCK_TIMEZONE_ID_UTC_CITY;
    settings->wifi.time_sync_mode = TIME_SYNC_MODE_AUTO;
    settings->night_mode.enabled = false;
    settings->night_mode.sunrise_brightness_enabled = true;
    settings->night_mode.sunrise_minutes = 20;
    settings->night_mode.sunrise_peak = 60;
    settings->night_mode.sunrise_chime = true;
    settings->night_mode.sunrise_face = 1; /* Daybreak, Dawn */
    settings->night_mode.start_hour = 22;
    settings->night_mode.start_minute = 0;
    settings->night_mode.end_hour = 7;
    settings->night_mode.end_minute = 0;
    settings->night_mode.brightness = 0;
    settings->night_mode.face = default_night_face();
    settings->skipped_alarm_index = -1;
    settings->home_assistant.enabled = false;
    settings->home_assistant.port = HOME_ASSISTANT_DEFAULT_PORT;

    for (size_t i = 0; i < MAX_ALARMS; ++i) {
        settings->alarms[i].enabled = false;
        settings->alarms[i].hour = 7;
        settings->alarms[i].minute = 0;
        settings->alarms[i].days_mask = 0x7F;
        settings->alarms[i].repeat_mode = ALARM_REPEAT_ONCE;
        settings->alarms[i].math_unlock_enabled = false;
        settings->alarms[i].sound = ALARM_SOUND_MORNING_LIGHT;
    }
}
