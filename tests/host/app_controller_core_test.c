#include <string.h>

#include "app/app_controller_core.h"
#include "domain/alarm_scheduler.h"
#include "domain/brightness_policy.h"
#include "domain/settings_policy.h"
#include "domain/timezone_rules.h"
#include "test_support.h"

typedef struct {
    time_t now;
    time_t set_epoch_value;
    uint8_t applied_timezone;
    bool auto_sync_enabled;
    int wifi_set_auto_sync_calls;
    int apply_timezone_calls;
    uint8_t brightness_value;
    int display_set_calls;
    int audio_init_calls;
    int audio_set_volume_calls;
    int audio_set_ascending_calls;
    int audio_start_alarm_calls;
    int audio_start_test_calls;
    uint8_t audio_last_sound;
    int audio_keep_calls;
    uint8_t audio_keep_mask;
    int audio_stop_calls;
    uint8_t audio_last_volume;
    bool audio_ascending_enabled;
    bool alarm_active;
    bool test_active;
    int wifi_init_calls;
    int wifi_scan_calls;
    int wifi_connect_calls;
    int wifi_forget_calls;
    int wifi_sync_calls;
    int wifi_init_result;
    int wifi_snapshot_calls;
    int ota_init_calls;
    int ota_init_result;
    bool ota_init_network_available;
    int ota_snapshot_calls;
    int ota_check_calls;
    int ota_install_calls;
    int ota_confirm_calls;
    int telemetry_init_calls;
    int telemetry_init_result;
    int telemetry_tick_calls;
    char wifi_connect_ssid[33];
    char wifi_connect_password[65];
    app_runtime_state_t wifi_snapshot;
    app_runtime_state_t ota_snapshot;
    int load_calls;
    int save_calls;
    int load_result;
    int save_result;
    app_settings_t stored_settings;
    int64_t monotonic_ms;
    int ui_refresh_calls;
    uint16_t permille_value;
    int permille_calls;
    int sunrise_chime_calls;
    uint8_t sunrise_chime_volume;
    int ha_init_calls;
    int ha_init_result;
    int ha_tick_calls;
    uint32_t ha_events;
    bool ha_last_enabled;
    ha_mqtt_command_t ha_queue[8];
    int ha_queue_len;
    int ha_queue_next;
    uint8_t ha_status;
} fake_env_t;

static fake_env_t *g_env;

static time_t fake_now(void)
{
    return g_env->now;
}

static void fake_set_epoch(time_t epoch)
{
    g_env->set_epoch_value = epoch;
}

static void fake_apply_timezone(uint8_t timezone_id)
{
    g_env->apply_timezone_calls += 1;
    g_env->applied_timezone = timezone_id;
}

static int fake_audio_init(uint8_t volume)
{
    g_env->audio_init_calls += 1;
    g_env->audio_last_volume = volume;
    return 0;
}

static void fake_audio_set_volume(uint8_t volume)
{
    g_env->audio_set_volume_calls += 1;
    g_env->audio_last_volume = volume;
}

static void fake_audio_set_ascending_enabled(bool enabled)
{
    g_env->audio_set_ascending_calls += 1;
    g_env->audio_ascending_enabled = enabled;
}

static int fake_audio_start_alarm(uint8_t volume, uint8_t sound)
{
    g_env->audio_start_alarm_calls += 1;
    g_env->audio_last_sound = sound;
    g_env->audio_last_volume = volume;
    g_env->alarm_active = true;
    return 0;
}

static int fake_audio_start_test(uint8_t volume, uint8_t sound)
{
    g_env->audio_start_test_calls += 1;
    g_env->audio_last_sound = sound;
    g_env->audio_last_volume = volume;
    g_env->test_active = true;
    return 0;
}

static int fake_audio_play_ui_click(uint8_t volume)
{
    g_env->audio_last_volume = volume;
    return 0;
}

static void fake_audio_stop(void)
{
    g_env->audio_stop_calls += 1;
    g_env->alarm_active = false;
    g_env->test_active = false;
}

static bool fake_audio_is_alarm_active(void)
{
    return g_env->alarm_active;
}

static bool fake_audio_is_test_active(void)
{
    return g_env->test_active;
}

static void fake_audio_keep_sounds(uint8_t mask)
{
    g_env->audio_keep_calls += 1;
    g_env->audio_keep_mask = mask;
}

static int fake_wifi_init(const app_settings_t *settings)
{
    g_env->wifi_init_calls += 1;
    EXPECT_STR_EQ(g_env->stored_settings.wifi.ssid, settings->wifi.ssid);
    return g_env->wifi_init_result;
}

static void fake_wifi_snapshot(app_runtime_state_t *runtime)
{
    g_env->wifi_snapshot_calls += 1;
    *runtime = g_env->wifi_snapshot;
}

static int fake_wifi_scan(void)
{
    g_env->wifi_scan_calls += 1;
    return 0;
}

static int fake_wifi_connect(const char *ssid, const char *password)
{
    g_env->wifi_connect_calls += 1;
    snprintf(g_env->wifi_connect_ssid, sizeof(g_env->wifi_connect_ssid), "%s", ssid);
    snprintf(g_env->wifi_connect_password, sizeof(g_env->wifi_connect_password), "%s", password);
    return 0;
}

static int fake_wifi_forget(void)
{
    g_env->wifi_forget_calls += 1;
    return 0;
}

static int fake_wifi_sync(void)
{
    g_env->wifi_sync_calls += 1;
    return 0;
}

static int fake_wifi_set_auto_sync(bool enabled)
{
    g_env->wifi_set_auto_sync_calls += 1;
    g_env->auto_sync_enabled = enabled;
    return 0;
}

static int fake_ota_init(bool network_available)
{
    g_env->ota_init_calls += 1;
    g_env->ota_init_network_available = network_available;
    return g_env->ota_init_result;
}

static void fake_ota_snapshot(app_runtime_state_t *runtime)
{
    g_env->ota_snapshot_calls += 1;
    runtime->ota_configured = g_env->ota_snapshot.ota_configured;
    runtime->ota_busy = g_env->ota_snapshot.ota_busy;
    runtime->ota_update_available = g_env->ota_snapshot.ota_update_available;
    runtime->ota_reboot_pending = g_env->ota_snapshot.ota_reboot_pending;
    runtime->ota_progress = g_env->ota_snapshot.ota_progress;
    snprintf(runtime->ota_status, sizeof(runtime->ota_status), "%s", g_env->ota_snapshot.ota_status);
    snprintf(runtime->ota_available_version,
             sizeof(runtime->ota_available_version),
             "%s",
             g_env->ota_snapshot.ota_available_version);
    snprintf(runtime->ota_running_partition,
             sizeof(runtime->ota_running_partition),
             "%s",
             g_env->ota_snapshot.ota_running_partition);
}

static int fake_ota_request_check(void)
{
    g_env->ota_check_calls += 1;
    return 0;
}

static int fake_ota_request_install(void)
{
    g_env->ota_install_calls += 1;
    return 0;
}

static void fake_ota_confirm_image(void)
{
    g_env->ota_confirm_calls += 1;
}

static int fake_telemetry_init(void)
{
    g_env->telemetry_init_calls += 1;
    return g_env->telemetry_init_result;
}

static void fake_telemetry_tick(const app_runtime_state_t *runtime, const app_settings_t *settings, time_t now)
{
    (void)runtime;
    (void)settings;
    (void)now;
    g_env->telemetry_tick_calls += 1;
}

static int fake_ha_init(void)
{
    g_env->ha_init_calls += 1;
    return g_env->ha_init_result;
}

static void fake_ha_tick(const app_runtime_state_t *runtime, const app_settings_t *settings, uint32_t events, time_t now)
{
    (void)runtime;
    (void)now;
    g_env->ha_tick_calls += 1;
    g_env->ha_events |= events;
    g_env->ha_last_enabled = settings->home_assistant.enabled;
}

static bool fake_ha_take_command(ha_mqtt_command_t *command)
{
    if (g_env->ha_queue_next >= g_env->ha_queue_len) {
        return false;
    }
    *command = g_env->ha_queue[g_env->ha_queue_next++];
    return true;
}

static void fake_ha_snapshot(app_runtime_state_t *runtime)
{
    runtime->home_assistant_status = g_env->ha_status;
}

static int fake_display_set_brightness(uint8_t hw_percent)
{
    g_env->display_set_calls += 1;
    g_env->brightness_value = hw_percent;
    return 0;
}

static int fake_display_set_level_permille(uint16_t permille)
{
    g_env->permille_calls += 1;
    g_env->permille_value = permille;
    return 0;
}

static int fake_audio_play_sunrise_chime(uint8_t volume)
{
    g_env->sunrise_chime_calls += 1;
    g_env->sunrise_chime_volume = volume;
    return 0;
}

static int fake_settings_load(app_settings_t *settings)
{
    g_env->load_calls += 1;
    *settings = g_env->stored_settings;
    return g_env->load_result;
}

static int fake_settings_save(const app_settings_t *settings)
{
    g_env->save_calls += 1;
    g_env->stored_settings = *settings;
    return g_env->save_result;
}

static int64_t fake_monotonic_ms(void *ctx)
{
    (void)ctx;
    return g_env->monotonic_ms;
}

static void fake_ui_refresh(void *ctx)
{
    (void)ctx;
    g_env->ui_refresh_calls += 1;
}

static const clock_time_service_t s_clock_service = {
    .now = fake_now,
    .set_epoch = fake_set_epoch,
    .apply_timezone = fake_apply_timezone,
};

static const audio_service_t s_audio_service = {
    .init = fake_audio_init,
    .set_volume = fake_audio_set_volume,
    .set_ascending_enabled = fake_audio_set_ascending_enabled,
    .start_alarm = fake_audio_start_alarm,
    .start_test = fake_audio_start_test,
    .play_ui_click = fake_audio_play_ui_click,
    .stop = fake_audio_stop,
    .is_alarm_active = fake_audio_is_alarm_active,
    .is_test_active = fake_audio_is_test_active,
    .keep_sounds = fake_audio_keep_sounds,
    .play_sunrise_chime = fake_audio_play_sunrise_chime,
};

static const wifi_service_t s_wifi_service = {
    .init = fake_wifi_init,
    .snapshot = fake_wifi_snapshot,
    .start_scan = fake_wifi_scan,
    .connect = fake_wifi_connect,
    .forget = fake_wifi_forget,
    .request_sync = fake_wifi_sync,
    .set_auto_sync = fake_wifi_set_auto_sync,
};

static const display_service_t s_display_service = {
    .set_brightness = fake_display_set_brightness,
    .set_level_permille = fake_display_set_level_permille,
};

static const ota_service_t s_ota_service = {
    .init = fake_ota_init,
    .snapshot = fake_ota_snapshot,
    .request_check = fake_ota_request_check,
    .request_install = fake_ota_request_install,
    .confirm_image = fake_ota_confirm_image,
};

static const telemetry_service_t s_telemetry_service = {
    .init = fake_telemetry_init,
    .tick = fake_telemetry_tick,
};

static const home_assistant_service_t s_home_assistant_service = {
    .init = fake_ha_init,
    .tick = fake_ha_tick,
    .take_command = fake_ha_take_command,
    .snapshot = fake_ha_snapshot,
};

static const settings_store_t s_settings_store = {
    .load = fake_settings_load,
    .save = fake_settings_save,
};

static app_controller_core_t make_core(fake_env_t *env)
{
    app_controller_core_t core;
    app_controller_core_config_t config = {
        .clock_service = &s_clock_service,
        .audio_service = &s_audio_service,
        .wifi_service = &s_wifi_service,
        .display_service = &s_display_service,
        .ota_service = &s_ota_service,
        .telemetry_service = &s_telemetry_service,
        .home_assistant_service = &s_home_assistant_service,
        .settings_store = &s_settings_store,
        .monotonic_ms = fake_monotonic_ms,
        .monotonic_ctx = NULL,
        .ui_refresh = fake_ui_refresh,
        .ui_refresh_ctx = NULL,
    };

    g_env = env;
    app_controller_core_init(&core, &config);
    return core;
}

static int test_bootstrap_and_action_flow(void)
{
    fake_env_t env = {0};
    app_controller_core_t core;
    app_action_result_t result;

    settings_policy_set_defaults(&env.stored_settings);
    env.stored_settings.version = 5;
    snprintf(env.stored_settings.wifi.ssid, sizeof(env.stored_settings.wifi.ssid), "SavedWiFi");
    env.stored_settings.wifi.timezone_offset_hours = 2;
    env.stored_settings.wifi.timezone_id = timezone_id_from_legacy_offset(2);
    env.stored_settings.last_synced_epoch = make_utc_time(2026, 3, 12, 8, 0, 0);
    env.now = make_utc_time(2026, 3, 12, 8, 5, 0);
    env.monotonic_ms = 100;
    core = make_core(&env);

    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, make_utc_time(2026, 3, 12, 7, 0, 0)));
    EXPECT_EQ_INT(1, env.load_calls);
    EXPECT_EQ_INT(1, env.audio_init_calls);
    EXPECT_EQ_INT(1, env.audio_set_ascending_calls);
    EXPECT_FALSE(env.audio_ascending_enabled);
    EXPECT_EQ_INT(1, env.wifi_init_calls);
    EXPECT_EQ_INT(1, env.ota_init_calls);
    EXPECT_TRUE(env.ota_init_network_available);
    EXPECT_EQ_INT(1, env.telemetry_init_calls);
    EXPECT_EQ_INT(timezone_id_from_legacy_offset(2), env.applied_timezone);
    EXPECT_EQ_INT(0, env.wifi_set_auto_sync_calls);
    /* The clock kept its time through the restart: it is not set back to the checkpoint. */
    EXPECT_EQ_INT(0, env.set_epoch_value);

    result = app_action_set_base_brightness(&core.state, 77, env.now);
    app_controller_core_apply_action_result(&core, &result, env.now);
    EXPECT_TRUE(core.state.settings_dirty);
    EXPECT_EQ_INT(1100, core.state.save_deadline_ms);
    EXPECT_EQ_INT(1, env.display_set_calls);
    EXPECT_EQ_INT(0, env.audio_set_volume_calls);
    EXPECT_EQ_INT(1, env.ui_refresh_calls);
    EXPECT_EQ_INT(77, env.brightness_value);

    /* A brightness step leaves the time zone and the time sync alone; a sync mode change does not. */
    result = app_action_set_base_brightness(&core.state, 78, env.now);
    app_controller_core_apply_action_result(&core, &result, env.now);
    EXPECT_EQ_INT(1, env.apply_timezone_calls);
    EXPECT_EQ_INT(0, env.wifi_set_auto_sync_calls);
    result = app_action_set_time_sync_mode(&core.state, TIME_SYNC_MODE_MANUAL, env.now);
    app_controller_core_apply_action_result(&core, &result, env.now);
    EXPECT_EQ_INT(1, env.wifi_set_auto_sync_calls);
    EXPECT_FALSE(env.auto_sync_enabled);
    result = app_action_set_timezone(&core.state, timezone_id_from_legacy_offset(3), env.now);
    app_controller_core_apply_action_result(&core, &result, env.now);
    EXPECT_EQ_INT(2, env.apply_timezone_calls);
    EXPECT_EQ_INT(timezone_id_from_legacy_offset(3), env.applied_timezone);

    result = app_action_set_ascending_alarm_enabled(&core.state, true);
    app_controller_core_apply_action_result(&core, &result, env.now);
    EXPECT_EQ_INT(2, env.audio_set_ascending_calls);
    EXPECT_TRUE(env.audio_ascending_enabled);

    result = app_action_request_wifi_scan(&core.state);
    app_controller_core_apply_action_result(&core, &result, env.now);
    EXPECT_EQ_INT(1, env.wifi_scan_calls);

    result = app_action_request_ota_check(&core.state);
    app_controller_core_apply_action_result(&core, &result, env.now);
    EXPECT_EQ_INT(1, env.ota_check_calls);
    return 0;
}

static int test_tick_and_save_debounce(void)
{
    fake_env_t env = {0};
    app_controller_core_t core;
    app_action_result_t result;

    settings_policy_set_defaults(&env.stored_settings);
    env.stored_settings.version = 5;
    env.stored_settings.alarm_volume = 55;
    env.now = make_utc_time(2026, 3, 12, 7, 0, 0);
    env.monotonic_ms = 0;
    env.wifi_snapshot.time_synced = true;
    env.wifi_snapshot.alarm_ringing = true;
    env.wifi_snapshot.wifi_scan_generation = 7;
    env.wifi_snapshot.wifi_scan_count = 2;
    snprintf(env.wifi_snapshot.wifi_scan_results[0].ssid,
             sizeof(env.wifi_snapshot.wifi_scan_results[0].ssid),
             "Office");
    env.wifi_snapshot.wifi_scan_results[0].rssi = -48;
    env.wifi_snapshot.wifi_scan_results[0].authmode = 3;
    snprintf(env.wifi_snapshot.wifi_scan_results[1].ssid,
             sizeof(env.wifi_snapshot.wifi_scan_results[1].ssid),
             "Guest");
    env.wifi_snapshot.wifi_scan_results[1].rssi = -67;
    env.wifi_snapshot.wifi_scan_results[1].authmode = 0;
    core = make_core(&env);

    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, env.now));

    result = app_action_set_alarm_volume(&core.state, 66, env.now);
    app_controller_core_apply_action_result(&core, &result, env.now);
    EXPECT_EQ_INT(1, env.audio_set_volume_calls);
    EXPECT_EQ_INT(2, env.audio_set_ascending_calls);
    EXPECT_EQ_INT(0, env.save_calls);

    env.monotonic_ms = 1500;
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(1, env.telemetry_tick_calls);
    EXPECT_EQ_INT(1, env.audio_start_alarm_calls);
    EXPECT_EQ_INT(0, env.save_calls);
    EXPECT_EQ_INT(env.now, core.state.settings.last_synced_epoch);
    EXPECT_EQ_INT(7, core.state.runtime.wifi_scan_generation);
    EXPECT_EQ_INT(2, (int)core.state.runtime.wifi_scan_count);
    EXPECT_STR_EQ("Office", core.state.runtime.wifi_scan_results[0].ssid);
    EXPECT_EQ_INT(-48, core.state.runtime.wifi_scan_results[0].rssi);

    env.monotonic_ms = 2600;
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(2, env.telemetry_tick_calls);
    EXPECT_EQ_INT(1, env.save_calls);
    EXPECT_EQ_INT(env.now, env.stored_settings.last_synced_epoch);
    return 0;
}

static int test_alarm_test_and_cancel_window(void)
{
    fake_env_t env = {0};
    app_controller_core_t core;
    app_action_result_t result;
    time_t now = make_utc_time(2026, 3, 12, 7, 0, 0);

    settings_policy_set_defaults(&env.stored_settings);
    env.stored_settings.version = 5;
    env.now = now;
    core = make_core(&env);
    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, now));

    app_controller_core_toggle_alarm_test(&core, now, ALARM_SOUND_MARIMBA);
    EXPECT_EQ_INT(1, env.audio_start_test_calls);
    EXPECT_EQ_INT(ALARM_SOUND_MARIMBA, env.audio_last_sound);
    EXPECT_TRUE(core.state.runtime.alarm_test_active);

    app_controller_core_stop_alarm_test(&core);
    EXPECT_EQ_INT(1, env.audio_stop_calls);
    EXPECT_FALSE(core.state.runtime.alarm_test_active);

    app_controller_core_stop_alarm_test(&core);
    EXPECT_EQ_INT(1, env.audio_stop_calls);

    app_controller_core_toggle_alarm_test(&core, now, ALARM_SOUND_MORNING_LIGHT);
    EXPECT_EQ_INT(2, env.audio_start_test_calls);
    EXPECT_TRUE(core.state.runtime.alarm_test_active);

    app_controller_core_toggle_alarm_test(&core, now, ALARM_SOUND_MORNING_LIGHT);
    EXPECT_EQ_INT(2, env.audio_stop_calls);
    EXPECT_FALSE(core.state.runtime.alarm_test_active);

    core.state.settings.alarms[0].enabled = true;
    core.state.settings.alarms[0].hour = 8;
    core.state.settings.alarms[0].minute = 30;
    core.state.settings.alarms[0].repeat_mode = ALARM_REPEAT_WEEKLY;
    core.state.settings.alarms[0].days_mask = (uint8_t)(1U << 5);
    alarm_scheduler_tick(&core.state.runtime, &core.state.settings, now);
    result = app_action_cancel_next_alarm(&core.state, now);
    app_controller_core_arm_cancel_revert_window(&core, 2500);
    EXPECT_TRUE(app_action_has_effect(&result, APP_EFFECT_SETTINGS_CHANGED));
    EXPECT_TRUE(app_controller_core_cancel_revert_window_active(&core));

    env.monotonic_ms = 3000;
    EXPECT_FALSE(app_controller_core_cancel_revert_window_active(&core));
    return 0;
}

static int test_alarm_auto_stop_and_brightness_fade(void)
{
    fake_env_t env = {0};
    app_controller_core_t core;
    time_t now = make_utc_time(2026, 3, 12, 23, 0, 0);

    settings_policy_set_defaults(&env.stored_settings);
    env.stored_settings.version = 5;
    env.stored_settings.night_mode.enabled = true;
    env.stored_settings.night_mode.start_hour = 22;
    env.stored_settings.night_mode.start_minute = 0;
    env.stored_settings.night_mode.end_hour = 7;
    env.stored_settings.night_mode.end_minute = 0;
    env.stored_settings.night_mode.brightness = 10;
    env.now = now;
    env.monotonic_ms = 0;
    core = make_core(&env);
    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, now));

    core.state.runtime.in_night_mode = true;
    core.state.runtime.alarm_ringing = true;
    core.state.runtime.effective_brightness = 100;
    core.state.applied_brightness = 100;
    env.alarm_active = true;
    env.wifi_snapshot = core.state.runtime;
    app_controller_core_tick(&core);
    EXPECT_TRUE(core.state.runtime.alarm_ringing);
    EXPECT_TRUE(core.state.alarm_auto_stop_armed);

    env.now = now + 601;
    env.monotonic_ms = 1000;
    env.wifi_snapshot = core.state.runtime;
    app_controller_core_tick(&core);
    EXPECT_FALSE(core.state.runtime.alarm_ringing);
    EXPECT_FALSE(core.state.alarm_auto_stop_armed);
    EXPECT_EQ_INT(1, env.audio_stop_calls);
    EXPECT_TRUE(core.state.brightness_fade_active);
    EXPECT_EQ_INT(10, core.state.runtime.effective_brightness);
    EXPECT_TRUE(env.brightness_value < 100);

    env.now = now + 605;
    env.monotonic_ms = 5000;
    env.wifi_snapshot = core.state.runtime;
    app_controller_core_tick(&core);
    EXPECT_FALSE(core.state.brightness_fade_active);
    EXPECT_EQ_INT(DISPLAY_BRIGHTNESS_MIN_PERCENT, env.brightness_value);
    return 0;
}

static int test_temporary_brightness_floor(void)
{
    fake_env_t env = {0};
    app_controller_core_t core;
    uint8_t badge_floor = brightness_policy_ui_to_hw(10);
    time_t now = make_utc_time(2026, 3, 12, 23, 0, 0);

    settings_policy_set_defaults(&env.stored_settings);
    env.stored_settings.version = 5;
    env.now = now;
    core = make_core(&env);
    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, now));

    core.state.runtime.effective_brightness = 0;
    app_controller_core_set_temporary_brightness_floor(&core, true, badge_floor);
    EXPECT_EQ_INT(badge_floor, env.brightness_value);

    app_controller_core_set_temporary_brightness_floor(&core, false, badge_floor);
    EXPECT_EQ_INT(DISPLAY_BRIGHTNESS_MIN_PERCENT, env.brightness_value);
    return 0;
}

static int test_sunrise_rises_finely_and_chimes_once(void)
{
    fake_env_t env = {0};
    app_controller_core_t core;
    time_t alarm = make_utc_time(2026, 3, 12, 6, 30, 0);
    uint16_t last;

    settings_policy_set_defaults(&env.stored_settings);
    env.stored_settings.version = 5;
    env.stored_settings.night_mode.enabled = true;
    env.stored_settings.night_mode.end_hour = 7;
    env.stored_settings.night_mode.brightness = 25;
    env.stored_settings.alarm_volume = 60;
    env.stored_settings.alarms[0].enabled = true;
    env.stored_settings.alarms[0].hour = 6;
    env.stored_settings.alarms[0].minute = 30;
    env.stored_settings.alarms[0].repeat_mode = ALARM_REPEAT_WEEKLY;
    env.stored_settings.alarms[0].days_mask = 0x7F;
    env.now = alarm - 25 * 60;
    core = make_core(&env);
    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, env.now));
    core.state.audio_available = true;
    core.config.wifi_service = NULL; /* its fake snapshot replaces the whole runtime */

    app_controller_core_tick(&core);
    EXPECT_EQ_INT(0, env.permille_calls);

    /* In the sunrise the backlight rises in per mille steps, up all the way. */
    env.now = alarm - 19 * 60;
    app_controller_core_tick(&core);
    EXPECT_TRUE(env.permille_calls > 0);
    last = env.permille_value;
    EXPECT_TRUE(last >= 250 && last < 260);
    env.now = alarm - 5 * 60;
    app_controller_core_tick(&core);
    EXPECT_TRUE(env.permille_value > last);
    EXPECT_EQ_INT(0, env.sunrise_chime_calls);

    /* The soft chime, a minute before, once. */
    env.now = alarm - 59;
    app_controller_core_tick(&core);
    env.now = alarm - 30;
    app_controller_core_tick(&core);

    EXPECT_EQ_INT(1, env.sunrise_chime_calls);
    EXPECT_EQ_INT(20, env.sunrise_chime_volume);

    /* Ringing: the alarm's full brightness, in percent again. */
    env.now = alarm;
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(DISPLAY_BRIGHTNESS_MAX_PERCENT, env.brightness_value);
    return 0;
}

static int test_sunrise_preview(void)
{
    fake_env_t env = {0};
    app_controller_core_t core;
    uint16_t last;

    settings_policy_set_defaults(&env.stored_settings);
    env.stored_settings.version = 5;
    env.stored_settings.night_mode.brightness = 25;
    env.stored_settings.alarm_volume = 60;
    env.now = make_utc_time(2026, 3, 12, 14, 0, 0);
    core = make_core(&env);
    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, env.now));
    core.state.audio_available = true;
    core.config.wifi_service = NULL;
    app_controller_core_tick(&core);

    /* From the night's level, finely, up; the chime where a minute before falls (950 of 20 min). */
    app_controller_core_sunrise_preview(&core, 0);
    EXPECT_TRUE(env.permille_value >= 250 && env.permille_value < 260);
    last = env.permille_value;
    app_controller_core_sunrise_preview(&core, 900);
    EXPECT_TRUE(env.permille_value > last);
    EXPECT_EQ_INT(0, env.sunrise_chime_calls);
    app_controller_core_sunrise_preview(&core, 960);
    app_controller_core_sunrise_preview(&core, 990);
    EXPECT_EQ_INT(1, env.sunrise_chime_calls);

    /* A tick in the middle keeps the preview's level. */
    last = env.permille_value;
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(last, env.permille_value);

    /* Its alarm: full brightness. Then back to the clock's own level. */
    app_controller_core_sunrise_preview(&core, 1001);
    EXPECT_EQ_INT(DISPLAY_BRIGHTNESS_MAX_PERCENT * 10, env.permille_value);
    app_controller_core_sunrise_preview(&core, -1);
    EXPECT_FALSE(core.state.sunrise_preview);
    env.now += 5;
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(core.state.runtime.effective_brightness, env.brightness_value);
    return 0;
}

/* The audio keeps rendered only the sounds the enabled alarms use, told when that changes. */
static int test_kept_alarm_sounds(void)
{
    fake_env_t env;
    app_controller_core_t core;
    app_action_result_t result;
    alarm_config_t alarm;

    memset(&env, 0, sizeof(env));
    settings_policy_set_defaults(&env.stored_settings);
    for (int i = 0; i < MAX_ALARMS; i++) {
        env.stored_settings.alarms[i].enabled = false;
    }
    env.stored_settings.alarms[1].enabled = true;
    env.stored_settings.alarms[1].sound = ALARM_SOUND_MARIMBA;
    env.stored_settings.alarms[2].sound = ALARM_SOUND_SINGING_BOWL; /* off: not kept */
    env.now = make_utc_time(2026, 3, 12, 8, 5, 0);
    core = make_core(&env);

    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, env.now));
    EXPECT_EQ_INT(1, env.audio_keep_calls);
    EXPECT_EQ_INT(1u << ALARM_SOUND_MARIMBA, env.audio_keep_mask);

    result = app_action_set_base_brightness(&core.state, 70, env.now);
    app_controller_core_apply_action_result(&core, &result, env.now);
    EXPECT_EQ_INT(1, env.audio_keep_calls);

    result = app_action_set_alarm_enabled(&core.state, 2, true, env.now);
    app_controller_core_apply_action_result(&core, &result, env.now);
    EXPECT_EQ_INT(2, env.audio_keep_calls);
    EXPECT_EQ_INT((1u << ALARM_SOUND_MARIMBA) | (1u << ALARM_SOUND_SINGING_BOWL), env.audio_keep_mask);

    alarm = core.state.settings.alarms[1];
    alarm.sound = ALARM_SOUND_WIND_CHIMES;
    result = app_action_save_alarm(&core.state, 1, &alarm, env.now);
    app_controller_core_apply_action_result(&core, &result, env.now);
    EXPECT_EQ_INT(3, env.audio_keep_calls);
    EXPECT_EQ_INT((1u << ALARM_SOUND_WIND_CHIMES) | (1u << ALARM_SOUND_SINGING_BOWL), env.audio_keep_mask);
    return 0;
}

/* A clock that comes up with no time (powered off) takes the last time it knew, else the
 * build's; one set by hand keeps a checkpoint too, as a synced one does. */
static int test_boot_time_restore_and_manual_checkpoint(void)
{
    fake_env_t env = {0};
    app_controller_core_t core;
    time_t fallback = make_utc_time(2025, 3, 9, 6, 0, 0);

    settings_policy_set_defaults(&env.stored_settings);
    env.stored_settings.last_synced_epoch = make_utc_time(2026, 3, 12, 8, 0, 0);
    env.stored_settings.wifi.time_sync_mode = TIME_SYNC_MODE_MANUAL;
    env.now = 0;
    core = make_core(&env);
    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, fallback));
    EXPECT_EQ_INT(env.stored_settings.last_synced_epoch, env.set_epoch_value);

    /* Running on (manual time, never synced): the checkpoint follows the clock. */
    env.now = env.stored_settings.last_synced_epoch + 400;
    env.monotonic_ms = 1000;
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(env.now, core.state.settings.last_synced_epoch);

    memset(&env, 0, sizeof(env));
    settings_policy_set_defaults(&env.stored_settings);
    core = make_core(&env);
    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, fallback));
    EXPECT_EQ_INT(fallback, env.set_epoch_value);

    /* Auto sync, not synced yet: no checkpoint of a time nobody knows. */
    env.now = fallback + 400;
    env.monotonic_ms = 1000;
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(0, core.state.settings.last_synced_epoch);
    return 0;
}

/* Wi-Fi, updates and telemetry that fail to start leave a clock that boots, keeps time, rings
 * and saves, and that never calls them again. */
static int test_boot_survives_failed_network_services(void)
{
    fake_env_t env = {0};
    app_controller_core_t core;
    app_action_result_t result;
    time_t alarm = make_utc_time(2026, 3, 12, 7, 0, 0);

    settings_policy_set_defaults(&env.stored_settings);
    env.stored_settings.version = 5;
    snprintf(env.stored_settings.wifi.ssid, sizeof(env.stored_settings.wifi.ssid), "SavedWiFi");
    env.stored_settings.alarms[0].enabled = true;
    env.stored_settings.alarms[0].hour = 7;
    env.stored_settings.alarms[0].minute = 0;
    env.stored_settings.alarms[0].repeat_mode = ALARM_REPEAT_WEEKLY;
    env.stored_settings.alarms[0].days_mask = 0x7F;
    env.wifi_init_result = -1;
    env.ota_init_result = -1;
    env.telemetry_init_result = -1;
    env.now = alarm - 120;
    core = make_core(&env);

    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, env.now));
    EXPECT_EQ_INT(1, env.wifi_init_calls);
    EXPECT_EQ_INT(1, env.ota_init_calls);
    EXPECT_FALSE(env.ota_init_network_available);
    EXPECT_EQ_INT(1, env.telemetry_init_calls);
    EXPECT_TRUE(core.state.audio_available);
    EXPECT_STR_EQ("Wi-Fi unavailable", core.state.runtime.wifi_status);

    /* The UI's network and update commands go nowhere. */
    result = app_action_request_wifi_scan(&core.state);
    app_controller_core_apply_action_result(&core, &result, env.now);
    result = app_action_request_ota_check(&core.state);
    app_controller_core_apply_action_result(&core, &result, env.now);
    result = app_action_set_time_sync_mode(&core.state, TIME_SYNC_MODE_MANUAL, env.now);
    app_controller_core_apply_action_result(&core, &result, env.now);
    EXPECT_EQ_INT(0, env.wifi_scan_calls);
    EXPECT_EQ_INT(0, env.ota_check_calls);
    EXPECT_EQ_INT(0, env.wifi_set_auto_sync_calls);

    env.monotonic_ms = 60 * 60 * 1000;
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(0, env.wifi_snapshot_calls);
    EXPECT_EQ_INT(0, env.ota_snapshot_calls);
    EXPECT_EQ_INT(0, env.ota_check_calls);
    EXPECT_EQ_INT(0, env.telemetry_tick_calls);
    EXPECT_EQ_INT(1, env.save_calls);
    EXPECT_EQ_INT(TIME_SYNC_MODE_MANUAL, env.stored_settings.wifi.time_sync_mode);
    EXPECT_FALSE(core.state.runtime.alarm_ringing);

    env.now = alarm;
    app_controller_core_tick(&core);
    EXPECT_TRUE(core.state.runtime.alarm_ringing);
    EXPECT_EQ_INT(1, env.audio_start_alarm_calls);
    EXPECT_STR_EQ("Wi-Fi unavailable", core.state.runtime.wifi_status);
    return 0;
}

/* Without the Wi-Fi, the update service still starts, told so (a new image is then not kept);
 * with it, a failed update service leaves the Wi-Fi as it was. */
static int test_update_service_follows_the_network(void)
{
    fake_env_t env = {0};
    app_controller_core_t core;

    settings_policy_set_defaults(&env.stored_settings);
    env.stored_settings.version = 5;
    env.ota_init_result = -1;
    env.now = make_utc_time(2026, 3, 12, 7, 0, 0);
    core = make_core(&env);

    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, env.now));
    EXPECT_TRUE(env.ota_init_network_available);
    EXPECT_TRUE(core.state.wifi_available);
    EXPECT_FALSE(core.state.ota_available);
    EXPECT_TRUE(core.state.telemetry_available);
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(1, env.wifi_snapshot_calls);
    EXPECT_EQ_INT(0, env.ota_snapshot_calls);
    EXPECT_EQ_INT(1, env.telemetry_tick_calls);
    return 0;
}

/* Settings that do not load are the defaults: the clock boots on them. */
static int test_boot_survives_failed_settings_load(void)
{
    fake_env_t env = {0};
    app_controller_core_t core;

    settings_policy_set_defaults(&env.stored_settings);
    env.stored_settings.alarm_volume = 3;
    env.load_result = -1;
    env.now = make_utc_time(2026, 3, 12, 7, 0, 0);
    core = make_core(&env);

    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, env.now));
    EXPECT_EQ_INT(1, env.load_calls);
    EXPECT_TRUE(core.state.settings.alarm_volume != 3);
    return 0;
}

/* A new firmware image is kept once the clock has run a minute, not at boot: a crash in its
 * first minute rolls it back. Even with the update service down, or it would be rolled back
 * at the next reboot. */
/* Home Assistant's commands run on the controller's tick as the clock's own controls do, a few
 * a tick; what the alarm did reaches it as events; a service that fails to start is left out. */
static int test_home_assistant_commands_and_events(void)
{
    fake_env_t env = {0};
    app_controller_core_t core;

    settings_policy_set_defaults(&env.stored_settings);
    env.stored_settings.home_assistant.enabled = true;
    env.stored_settings.alarms[0].enabled = true;
    env.stored_settings.alarms[0].hour = 7;
    env.stored_settings.alarms[0].minute = 0;
    env.stored_settings.alarms[0].repeat_mode = ALARM_REPEAT_WEEKLY;
    env.stored_settings.alarms[0].days_mask = 0x7F;
    env.now = make_utc_time(2026, 3, 12, 6, 59, 58);
    env.ha_status = HOME_ASSISTANT_STATUS_CONNECTED;
    env.wifi_init_result = -1; /* the fake Wi-Fi's snapshot replaces the whole runtime state */
    core = make_core(&env);
    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, env.now));
    EXPECT_EQ_INT(1, env.ha_init_calls);

    app_controller_core_tick(&core);
    EXPECT_EQ_INT(1, env.ha_tick_calls);
    EXPECT_TRUE(env.ha_last_enabled);
    EXPECT_EQ_INT(0, env.ha_events);
    EXPECT_EQ_INT(HOME_ASSISTANT_STATUS_CONNECTED, core.state.runtime.home_assistant_status);

    env.now = make_utc_time(2026, 3, 12, 7, 0, 0);
    app_controller_core_tick(&core);
    EXPECT_TRUE(core.state.runtime.alarm_ringing);
    EXPECT_EQ_INT(HA_MQTT_EVENT_RINGING, env.ha_events);
    EXPECT_EQ_INT(1, env.audio_start_alarm_calls);

    /* Snooze from Home Assistant: the alarm stops sounding on that tick. */
    env.ha_events = 0;
    env.ha_queue[env.ha_queue_len++] = (ha_mqtt_command_t) {.type = HA_MQTT_COMMAND_SNOOZE};
    env.now += 1;
    app_controller_core_tick(&core);
    EXPECT_FALSE(core.state.runtime.alarm_ringing);
    EXPECT_TRUE(core.state.runtime.snooze_active);
    EXPECT_FALSE(env.alarm_active);
    EXPECT_EQ_INT(HA_MQTT_EVENT_SNOOZED, env.ha_events);

    /* Six brightness commands at once: four this tick, the rest the next. */
    env.ha_events = 0;
    for (int i = 0; i < 6; i++) {
        env.ha_queue[env.ha_queue_len++] =
            (ha_mqtt_command_t) {.type = HA_MQTT_COMMAND_BRIGHTNESS, .value = (uint8_t)(10 * (i + 1))};
    }
    env.now += 1;
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(brightness_policy_ui_to_hw(40), core.state.settings.base_brightness);
    EXPECT_TRUE(core.state.settings_dirty);
    env.now += 1;
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(brightness_policy_ui_to_hw(60), core.state.settings.base_brightness);
    EXPECT_EQ_INT(0, env.ha_events);

    /* Stop calls the snooze off. */
    env.ha_queue[env.ha_queue_len++] = (ha_mqtt_command_t) {.type = HA_MQTT_COMMAND_STOP_ALARM};
    env.now += 1;
    app_controller_core_tick(&core);
    EXPECT_FALSE(core.state.runtime.snooze_active);
    EXPECT_EQ_INT(HA_MQTT_EVENT_STOPPED, env.ha_events);

    /* Skipped from the clock's own banner reaches Home Assistant too. */
    {
        app_action_result_t result = app_action_cancel_next_alarm(&core.state, env.now);

        env.ha_events = 0;
        app_controller_core_apply_action_result(&core, &result, env.now);
        env.now += 1;
        app_controller_core_tick(&core);
        EXPECT_EQ_INT(HA_MQTT_EVENT_SKIPPED, env.ha_events);
    }

    /* A service that does not start is never ticked. */
    memset(&env, 0, sizeof(env));
    settings_policy_set_defaults(&env.stored_settings);
    env.ha_init_result = -1;
    env.now = make_utc_time(2026, 3, 12, 6, 0, 0);
    core = make_core(&env);
    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, env.now));
    env.ha_queue[env.ha_queue_len++] = (ha_mqtt_command_t) {.type = HA_MQTT_COMMAND_BRIGHTNESS, .value = 90};
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(0, env.ha_tick_calls);
    EXPECT_EQ_INT(0, env.ha_queue_next);
    EXPECT_EQ_INT(HOME_ASSISTANT_STATUS_OFF, core.state.runtime.home_assistant_status);
    return 0;
}

static int test_new_image_kept_after_a_minute(void)
{
    fake_env_t env = {0};
    app_controller_core_t core;

    settings_policy_set_defaults(&env.stored_settings);
    env.stored_settings.version = 5;
    env.ota_init_result = -1;
    env.now = make_utc_time(2026, 3, 12, 7, 0, 0);
    env.monotonic_ms = 5000;
    core = make_core(&env);

    EXPECT_EQ_INT(0, app_controller_core_bootstrap(&core, env.now));
    EXPECT_EQ_INT(0, env.ota_confirm_calls);
    env.monotonic_ms = 5000 + 59999;
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(0, env.ota_confirm_calls);
    env.monotonic_ms = 5000 + 60000;
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(1, env.ota_confirm_calls);
    env.monotonic_ms += 3600 * 1000;
    app_controller_core_tick(&core);
    EXPECT_EQ_INT(1, env.ota_confirm_calls);
    return 0;
}

int main(void)
{
    int status;

    test_use_utc();

    status = test_boot_survives_failed_network_services();
    if (status != 0) {
        return status;
    }

    status = test_home_assistant_commands_and_events();
    if (status != 0) {
        return status;
    }

    status = test_new_image_kept_after_a_minute();
    if (status != 0) {
        return status;
    }

    status = test_update_service_follows_the_network();
    if (status != 0) {
        return status;
    }

    status = test_boot_survives_failed_settings_load();
    if (status != 0) {
        return status;
    }

    status = test_bootstrap_and_action_flow();
    if (status != 0) {
        return status;
    }

    status = test_tick_and_save_debounce();
    if (status != 0) {
        return status;
    }

    status = test_alarm_test_and_cancel_window();
    if (status != 0) {
        return status;
    }

    status = test_alarm_auto_stop_and_brightness_fade();
    if (status != 0) {
        return status;
    }

    status = test_sunrise_rises_finely_and_chimes_once();
    if (status != 0) {
        return status;
    }

    status = test_sunrise_preview();
    if (status != 0) {
        return status;
    }

    status = test_kept_alarm_sounds();
    if (status != 0) {
        return status;
    }

    status = test_temporary_brightness_floor();
    if (status != 0) {
        return status;
    }

    return test_boot_time_restore_and_manual_checkpoint();
}
