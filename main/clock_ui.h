#pragma once

#include <stdbool.h>
#include <time.h>

#include "esp_err.h"

#include "app_settings.h"

typedef struct {
    void (*on_set_base_brightness)(void *user_ctx, uint8_t hw_percent);
    void (*on_set_runtime_night_brightness)(void *user_ctx, uint8_t hw_percent);
    void (*on_set_temporary_brightness_floor)(void *user_ctx, bool enabled, uint8_t hw_percent);
    void (*on_set_current_face)(void *user_ctx, clock_face_id_t face);
    void (*on_set_face_theme)(void *user_ctx, clock_face_id_t face, uint8_t theme);
    void (*on_set_night_face)(void *user_ctx, clock_face_id_t face);
    void (*on_set_timezone)(void *user_ctx, uint8_t timezone_id);
    void (*on_set_time_sync_mode)(void *user_ctx, time_sync_mode_t mode);
    void (*on_set_manual_time)(void *user_ctx, uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute);
    void (*on_save_wifi_credentials)(void *user_ctx, const char *ssid, const char *password);
    void (*on_wifi_scan_requested)(void *user_ctx);
    void (*on_wifi_forget_requested)(void *user_ctx);
    void (*on_wifi_sync_requested)(void *user_ctx);
    void (*on_ota_check_requested)(void *user_ctx);
    void (*on_ota_install_requested)(void *user_ctx);
    void (*on_ui_click_feedback)(void *user_ctx);
    void (*on_boot_chime)(void *user_ctx); /* the face opens after boot: the start chime */
    void (*on_restart_requested)(void *user_ctx); /* Settings › Other › Restart, confirmed */
    /* After boot: ms 0 turns the backlight off at once, otherwise it comes up from off to its
     * level over ms. */
    void (*on_boot_backlight)(void *user_ctx, uint32_t ms);
    void (*on_set_ui_click_sound_enabled)(void *user_ctx, bool enabled);
    void (*on_set_ui_click_volume)(void *user_ctx, uint8_t volume);
    void (*on_set_language)(void *user_ctx, clock_language_t language);
    void (*on_set_ui_style)(void *user_ctx, clock_ui_style_t style);
    void (*on_set_default_alarm_sound)(void *user_ctx, uint8_t sound);
    void (*on_set_night_mode_enabled)(void *user_ctx, bool enabled);
    void (*on_set_night_now)(void *user_ctx, bool night);
    void (*on_set_night_schedule)(void *user_ctx,
                                  uint8_t start_hour,
                                  uint8_t start_minute,
                                  uint8_t end_hour,
                                  uint8_t end_minute);
    void (*on_set_night_brightness)(void *user_ctx, uint8_t hw_percent);
    void (*on_set_night_sunrise_brightness_enabled)(void *user_ctx, bool enabled);
    void (*on_set_night_sunrise_options)(void *user_ctx, uint8_t minutes, uint8_t peak, bool chime, uint8_t face);
    /* The sunrise's preview: progress 0..1000 through it, above 1000 the alarm, negative over. */
    void (*on_sunrise_preview)(void *user_ctx, int16_t progress);
    void (*on_set_alarm_volume)(void *user_ctx, uint8_t volume);
    void (*on_set_ascending_alarm_enabled)(void *user_ctx, bool enabled);
    void (*on_set_snooze_minutes)(void *user_ctx, uint8_t minutes);
    void (*on_set_alarm_enabled)(void *user_ctx, uint8_t alarm_index, bool enabled);
    void (*on_save_alarm)(void *user_ctx, uint8_t alarm_index, const alarm_config_t *alarm);
    void (*on_delete_alarm)(void *user_ctx, uint8_t alarm_index);
    void (*on_alarm_snooze_requested)(void *user_ctx);
    void (*on_alarm_stop_requested)(void *user_ctx);
    void (*on_alarm_test_requested)(void *user_ctx, uint8_t sound);
    void (*on_alarm_test_stop_requested)(void *user_ctx);
    void (*on_next_alarm_cancel_requested)(void *user_ctx);
    void (*on_next_alarm_cancel_undo_requested)(void *user_ctx);
    /* Settings › Other › Home Assistant: the switch, broker, port and login, all at once. */
    void (*on_set_home_assistant)(void *user_ctx, const home_assistant_settings_t *config);
} clock_ui_callbacks_t;

esp_err_t clock_ui_begin_boot(const app_settings_t *settings,
                              const app_runtime_state_t *runtime,
                              const clock_ui_callbacks_t *callbacks,
                              void *user_ctx);
esp_err_t clock_ui_finish_boot(void);
void clock_ui_tick(time_t now);
void clock_ui_refresh(void);
