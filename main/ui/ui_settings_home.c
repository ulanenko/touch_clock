/*
 * Settings › Other › Home Assistant: the switch with the connection's status, the MQTT broker
 * (host or IP), its port, and the login Home Assistant's broker gives the clock. Each field is
 * edited on the text entry screen (ui_settings_entry.c), the password masked as Wi-Fi's.
 * Every change goes to the controller as the whole setting (request_set_home_assistant).
 */
#include "ui/ui_settings_internal.h"

#include <stdio.h>
#include <string.h>

#include "domain/ha_mqtt.h"

enum {
    HA_FIELD_BROKER = 0,
    HA_FIELD_PORT,
    HA_FIELD_USERNAME,
    HA_FIELD_PASSWORD,
    HA_FIELD_COUNT,
};

static const ui_l10n_str_t s_home_assistant = UI_L10N_STR("Home Assistant", "Home Assistant", "Home Assistant",
                                                          "Home Assistant", "Home Assistant");
static const ui_l10n_str_t s_broker_section = UI_L10N_STR("MQTT broker", "Broker MQTT", "Брокер MQTT", "Брокер MQTT",
                                                          "MQTT-broker");
static const ui_l10n_str_t s_fields[HA_FIELD_COUNT] = {
    [HA_FIELD_BROKER] = UI_L10N_STR("Broker", "Broker", "Брокер", "Брокер", "Broker"),
    [HA_FIELD_PORT] = UI_L10N_STR("Port", "Port", "Порт", "Порт", "Poort"),
    [HA_FIELD_USERNAME] = UI_L10N_STR("Username", "Użytkownik", "Логін", "Логин", "Gebruikersnaam"),
    [HA_FIELD_PASSWORD] = UI_L10N_STR("Password", "Hasło", "Пароль", "Пароль", "Wachtwoord"),
};
static const ui_l10n_str_t s_not_set = UI_L10N_STR("Not set", "Nie ustawiono", "Не задано", "Не задано",
                                                   "Niet ingesteld");
static const ui_l10n_str_t s_host_hint = UI_L10N_STR("Host name or IP", "Nazwa hosta lub IP", "Хост або IP",
                                                     "Хост или IP", "Hostnaam of IP");
static const ui_l10n_str_t s_note = UI_L10N_STR(
    "Make a Home Assistant user for the clock and enter it here. The clock then shows up under MQTT.",
    "Utwórz w Home Assistant użytkownika dla zegara i wpisz go tutaj. Zegar pojawi się wtedy w MQTT.",
    "Створіть у Home Assistant користувача для годинника й введіть його тут. Годинник буде видно в MQTT.",
    "Создайте в Home Assistant пользователя для часов и введите его здесь. Часы появятся в MQTT.",
    "Maak in Home Assistant een gebruiker voor de klok en vul die hier in. De klok verschijnt dan onder MQTT.");
static const ui_l10n_str_t s_status[] = {
    [HOME_ASSISTANT_STATUS_OFF] = UI_L10N_STR("Off", "Wył.", "Вимк.", "Выкл.", "Uit"),
    [HOME_ASSISTANT_STATUS_NO_BROKER] = UI_L10N_STR("Enter a broker", "Podaj brokera", "Вкажіть брокер",
                                                    "Укажите брокер", "Voer een broker in"),
    [HOME_ASSISTANT_STATUS_CONNECTING] = UI_L10N_STR("Connecting…", "Łączenie…", "Підключення…", "Подключение…",
                                                     "Verbinden…"),
    [HOME_ASSISTANT_STATUS_CONNECTED] = UI_L10N_STR("Connected", "Połączono", "Підключено", "Подключено",
                                                    "Verbonden"),
    [HOME_ASSISTANT_STATUS_REFUSED] = UI_L10N_STR("Broker refused login", "Broker odrzucił logowanie",
                                                  "Брокер відхилив вхід", "Брокер отклонил вход",
                                                  "Broker weigerde login"),
    [HOME_ASSISTANT_STATUS_UNREACHABLE] = UI_L10N_STR("Can't reach broker", "Brak dostępu do brokera",
                                                      "Брокер недоступний", "Брокер недоступен",
                                                      "Broker onbereikbaar"),
};

#define HA_VALUE_MAX_W 250

const char *st_home_assistant_status_text(clock_ui_context_t *ctx)
{
    uint8_t status = ctx->runtime->home_assistant_status;

    if (status >= sizeof(s_status) / sizeof(s_status[0])) {
        status = HOME_ASSISTANT_STATUS_OFF;
    }
    return ui_l10n_str(ctx, &s_status[status]);
}

/* --- Entry ----------------------------------------------------------------------------- */

static void entry_cancel_cb(lv_event_t *e)
{
    st_home_entry_close(lv_event_get_user_data(e));
}

static void entry_save_cb(lv_event_t *e)
{
    clock_ui_context_t *ctx = lv_event_get_user_data(e);
    clock_ui_settings_state_t *st = ST(ctx);
    home_assistant_settings_t config = ctx->settings->home_assistant;
    const char *text = lv_textarea_get_text(st->ha_entry.field);

    if (!st->ha_entry_open) {
        return;
    }
    if (text == NULL) {
        text = "";
    }
    switch (st->ha_editing) {
    case HA_FIELD_BROKER:
        snprintf(config.host, sizeof(config.host), "%s", text);
        break;
    case HA_FIELD_PORT:
        if (!ha_mqtt_parse_port(text, &config.port)) {
            return; /* not a port: the entry stays open */
        }
        break;
    case HA_FIELD_USERNAME:
        snprintf(config.username, sizeof(config.username), "%s", text);
        break;
    case HA_FIELD_PASSWORD:
    default:
        snprintf(config.password, sizeof(config.password), "%s", text);
        break;
    }
    request_set_home_assistant(ctx, &config);
    memset(&config, 0, sizeof(config));
    st_home_entry_close(ctx);
    st_home_sync(ctx, true);
}

void st_home_entry_open(clock_ui_context_t *ctx, uint8_t field)
{
    clock_ui_settings_state_t *st = ST(ctx);
    const home_assistant_settings_t *ha = &ctx->settings->home_assistant;
    char port[8];
    const char *text;
    const char *placeholder;
    lv_keyboard_mode_t mode = LV_KEYBOARD_MODE_TEXT_LOWER;

    if (field >= HA_FIELD_COUNT) {
        return;
    }
    if (st->ha_entry.root == NULL) {
        st_entry_opts_t opts = {
            .eyebrow = ST_STR(&s_home_assistant),
            .confirm = ST_ID(L10N_SAVE),
            .meta = false,
            .on_confirm = entry_save_cb,
            .on_cancel = entry_cancel_cb,
        };

        st_entry_build(ctx, &st->ha_entry, &opts);
    }
    st->ha_editing = field;
    switch (field) {
    case HA_FIELD_BROKER:
        text = ha->host;
        placeholder = ui_l10n_str(ctx, &s_host_hint);
        mode = KIT_KEYBOARD_MODE_ADDRESS;
        break;
    case HA_FIELD_PORT:
        snprintf(port, sizeof(port), "%u", (unsigned)ha->port);
        text = port;
        placeholder = "1883";
        mode = LV_KEYBOARD_MODE_NUMBER;
        break;
    case HA_FIELD_USERNAME:
        text = ha->username;
        placeholder = ui_l10n_str(ctx, &s_fields[HA_FIELD_USERNAME]);
        break;
    case HA_FIELD_PASSWORD:
    default:
        /* The saved one, masked: Save without a change keeps it. */
        text = ha->password;
        placeholder = ui_l10n_text(ctx, L10N_PASSWORD);
        break;
    }
    st_entry_set_password(&st->ha_entry, field == HA_FIELD_PASSWORD);
    lv_textarea_set_accepted_chars(st->ha_entry.field, field == HA_FIELD_PORT ? "0123456789" : NULL);
    lv_textarea_set_max_length(st->ha_entry.field, field == HA_FIELD_PORT ? 5 : 64);
    st->ha_entry_open = true;
    st_entry_show(&st->ha_entry, st->pages[UI_ST_HOME_ASSISTANT].root, ui_l10n_str(ctx, &s_fields[field]), text,
                  placeholder, mode);
}

void st_home_entry_close(clock_ui_context_t *ctx)
{
    clock_ui_settings_state_t *st = ST(ctx);

    st->ha_entry_open = false;
    st_entry_hide(&st->ha_entry);
}

/* --- Page ------------------------------------------------------------------------------ */

static void switch_cb(lv_event_t *e)
{
    clock_ui_context_t *ctx = lv_event_get_user_data(e);
    home_assistant_settings_t config = ctx->settings->home_assistant;

    if (ctx->suppress_events) {
        return;
    }
    config.enabled = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
    request_set_home_assistant(ctx, &config);
    memset(&config, 0, sizeof(config));
    st_home_sync(ctx, false);
}

static void field_cb(lv_event_t *e)
{
    ui_st_item_t *item = lv_event_get_user_data(e);

    st_home_entry_open(item->ui, item->index);
}

void st_home_build(clock_ui_context_t *ctx)
{
    const ui_skin_t *sk = ui_skin();
    clock_ui_settings_state_t *st = ST(ctx);
    kit_page_t *p;
    lv_obj_t *group;
    lv_obj_t *label;
    kit_row_t row;
    kit_row_opts_t o = {0};

    p = st_page_begin(ctx, UI_ST_HOME_ASSISTANT, ui_skin_is_orbit() ? ST_NONE : ST_ID(L10N_OTHER),
                      ST_STR(&s_home_assistant), KIT_NAV_BACK);
    group = kit_group(p->content);
    o.trail = KIT_TRAIL_SWITCH;
    o.tint = sk->tint_other;
    o.subtitle = " ";
    if (ui_skin_is_orbit()) {
        o.icon = KIT_ICON_SYNC;
    }
    st_row(ctx, &row, group, &o, ST_ID(L10N_ENABLED), ST_NONE);
    st->ha_switch = row.control;
    st->ha_status = row.subtitle;
    st_keep_gestures(row.control);
    lv_obj_add_event_cb(row.control, switch_cb, LV_EVENT_VALUE_CHANGED, ctx);

    label = kit_section_label(p->content, "");
    st_bind(ctx, label, ST_STR(&s_broker_section));
    group = kit_group(p->content);
    for (int i = 0; i < HA_FIELD_COUNT; i++) {
        o = (kit_row_opts_t) {0};
        o.trail = KIT_TRAIL_VALUE;
        o.value = " ";
        o.value_chevron = true;
        o.on_click = field_cb;
        o.user_data = &st->ha_item[i];
        st->ha_item[i].ui = ctx;
        st->ha_item[i].index = (uint8_t)i;
        st_row(ctx, &row, group, &o, ST_STR(&s_fields[i]), ST_NONE);
        st->ha_value[i] = row.value;
        lv_obj_set_style_max_width(row.value, HA_VALUE_MAX_W, 0);
        lv_label_set_long_mode(row.value, LV_LABEL_LONG_MODE_DOTS);
    }

    label = st_label(ctx, p->content, KIT_TEXT_CAPTION, ST_STR(&s_note));
    lv_obj_set_width(label, lv_pct(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_align(label, ui_skin_is_atelier() ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_margin_top(label, 12, 0);
    if (ui_skin_is_orbit()) {
        lv_obj_set_style_pad_hor(label, 28, 0);
    }
}

void st_home_sync(clock_ui_context_t *ctx, bool force)
{
    clock_ui_settings_state_t *st = ST(ctx);
    const home_assistant_settings_t *ha = &ctx->settings->home_assistant;
    const char *not_set = ui_l10n_str(ctx, &s_not_set);
    char port[8];

    LV_UNUSED(force);
    if (!st->built[UI_ST_HOME_ASSISTANT]) {
        return;
    }
    kit_switch_set(st->ha_switch, ha->enabled);
    kit_label_set_text_if_changed(st->ha_status, st_home_assistant_status_text(ctx));
    snprintf(port, sizeof(port), "%u", (unsigned)ha->port);
    kit_label_set_text_if_changed(st->ha_value[HA_FIELD_BROKER], ha->host[0] != '\0' ? ha->host : not_set);
    kit_label_set_text_if_changed(st->ha_value[HA_FIELD_PORT], port);
    kit_label_set_text_if_changed(st->ha_value[HA_FIELD_USERNAME], ha->username[0] != '\0' ? ha->username : not_set);
    /* The password is never shown here, nor its length. */
    kit_label_set_text_if_changed(st->ha_value[HA_FIELD_PASSWORD],
                                  ha->password[0] != '\0' ? "\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2"
                                                          : not_set);
}
