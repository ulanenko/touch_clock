#include "domain/ha_mqtt.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "domain/brightness_policy.h"
#include "domain/face_catalog.h"

#define TOPIC_ROOT "orbion/"
#define DISCOVERY_ROOT "homeassistant/device/"
#define COMMAND_DIR "/cmd/"

typedef struct {
    char *out;
    size_t size;
    size_t len;
    bool overflow;
} ha_buf_t;

static void buf_init(ha_buf_t *b, char *out, size_t size)
{
    b->out = out;
    b->size = size;
    b->len = 0;
    b->overflow = size == 0;
    if (size > 0) {
        out[0] = '\0';
    }
}

static void buf_printf(ha_buf_t *b, const char *fmt, ...)
{
    va_list args;
    int n;

    if (b->overflow) {
        return;
    }
    va_start(args, fmt);
    n = vsnprintf(b->out + b->len, b->size - b->len, fmt, args);
    va_end(args);
    if (n < 0 || (size_t)n >= b->size - b->len) {
        b->overflow = true;
        b->out[b->len] = '\0';
        return;
    }
    b->len += (size_t)n;
}

/* A JSON string: quotes, backslashes and control characters escaped. */
static void buf_json_string(ha_buf_t *b, const char *text)
{
    buf_printf(b, "\"");
    for (const unsigned char *c = (const unsigned char *)(text != NULL ? text : ""); *c != '\0'; c++) {
        if (*c == '"' || *c == '\\') {
            buf_printf(b, "\\%c", *c);
        } else if (*c < 0x20) {
            buf_printf(b, "\\u%04x", (unsigned)*c);
        } else {
            buf_printf(b, "%c", *c);
        }
    }
    buf_printf(b, "\"");
}

static int buf_result(const ha_buf_t *b)
{
    return b->overflow ? -1 : (int)b->len;
}

void ha_mqtt_node_id(const uint8_t mac[6], char *out, size_t size)
{
    snprintf(out, size, "orbion_%02x%02x%02x", mac[3], mac[4], mac[5]);
}

void ha_mqtt_topics_init(ha_mqtt_topics_t *topics, const char *node_id)
{
    memset(topics, 0, sizeof(*topics));
    snprintf(topics->node_id, sizeof(topics->node_id), "%s", node_id);
    snprintf(topics->availability, sizeof(topics->availability), TOPIC_ROOT "%s/availability", topics->node_id);
    snprintf(topics->state, sizeof(topics->state), TOPIC_ROOT "%s/state", topics->node_id);
    snprintf(topics->event, sizeof(topics->event), TOPIC_ROOT "%s/event", topics->node_id);
    snprintf(topics->commands, sizeof(topics->commands), TOPIC_ROOT "%s" COMMAND_DIR "+", topics->node_id);
    snprintf(topics->discovery, sizeof(topics->discovery), DISCOVERY_ROOT "%s/config", topics->node_id);
}

static bool host_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' ||
           c == '_';
}

bool ha_mqtt_broker_uri(const home_assistant_settings_t *config, char *out, size_t size)
{
    const char *host;
    const char *scheme = "mqtt";
    size_t len;
    int n;

    if (config == NULL || out == NULL || size == 0) {
        return false;
    }
    out[0] = '\0';
    host = config->host;
    while (*host == ' ') {
        host++;
    }
    if (strncmp(host, "mqtts://", 8) == 0) {
        scheme = "mqtts";
        host += 8;
    } else if (strncmp(host, "mqtt://", 7) == 0) {
        host += 7;
    }
    len = strnlen(host, sizeof(config->host));
    while (len > 0 && (host[len - 1] == ' ' || host[len - 1] == '/')) {
        len--;
    }
    if (len == 0) {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        if (!host_char(host[i])) {
            return false;
        }
    }
    n = snprintf(out, size, "%s://%.*s:%u", scheme, (int)len, host,
                 (unsigned)(config->port != 0 ? config->port : HOME_ASSISTANT_DEFAULT_PORT));
    if (n < 0 || (size_t)n >= size) {
        out[0] = '\0';
        return false;
    }
    return true;
}

bool ha_mqtt_parse_port(const char *text, uint16_t *port)
{
    uint32_t value = 0;

    if (text == NULL || text[0] == '\0') {
        return false;
    }
    for (const char *c = text; *c != '\0'; c++) {
        if (*c < '0' || *c > '9' || c - text >= 5) {
            return false;
        }
        value = value * 10U + (uint32_t)(*c - '0');
    }
    if (value == 0 || value > 65535U) {
        return false;
    }
    *port = (uint16_t)value;
    return true;
}

void ha_mqtt_state_from(const app_runtime_state_t *runtime, const app_settings_t *settings, ha_mqtt_state_t *state)
{
    memset(state, 0, sizeof(*state));
    state->next_alarm = runtime->next_alarm_epoch > 0 ? runtime->next_alarm_epoch : 0;
    state->ringing = runtime->alarm_ringing;
    state->sunrise = runtime->sunrise_active;
    state->brightness = brightness_policy_hw_to_ui(brightness_policy_slider_hw(runtime, settings));
    state->face = settings->current_face;
    state->wifi_connected = runtime->wifi_connected;
    state->rssi = runtime->wifi_connected ? runtime->wifi_rssi : 0;
    snprintf(state->ip, sizeof(state->ip), "%s", runtime->wifi_connected ? runtime->wifi_ip : "");
}

bool ha_mqtt_state_equal(const ha_mqtt_state_t *a, const ha_mqtt_state_t *b)
{
    return a->next_alarm == b->next_alarm && a->ringing == b->ringing && a->sunrise == b->sunrise &&
           a->brightness == b->brightness && a->face == b->face && a->wifi_connected == b->wifi_connected &&
           a->rssi == b->rssi && strcmp(a->ip, b->ip) == 0;
}

int ha_mqtt_state_payload(const ha_mqtt_state_t *state, char *out, size_t size)
{
    ha_buf_t b;
    struct tm utc;

    buf_init(&b, out, size);
    buf_printf(&b, "{\"next_alarm\":");
    /* ISO 8601 in UTC; Home Assistant shows it in its own time zone. JSON null renders as
     * "None" in the value template, which a timestamp sensor takes as unknown. */
    if (state->next_alarm > 0 && gmtime_r(&state->next_alarm, &utc) != NULL) {
        buf_printf(&b, "\"%04d-%02d-%02dT%02d:%02d:%02d+00:00\"", utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                   utc.tm_hour, utc.tm_min, utc.tm_sec);
    } else {
        buf_printf(&b, "null");
    }
    buf_printf(&b, ",\"ringing\":\"%s\",\"sunrise\":\"%s\",\"brightness\":%u,\"face\":",
               state->ringing ? "ON" : "OFF", state->sunrise ? "ON" : "OFF", (unsigned)state->brightness);
    buf_json_string(&b, face_catalog_name(state->face));
    if (state->wifi_connected) {
        buf_printf(&b, ",\"rssi\":%d,\"ip\":", state->rssi);
        buf_json_string(&b, state->ip);
    } else {
        buf_printf(&b, ",\"rssi\":null,\"ip\":null");
    }
    buf_printf(&b, "}");
    return buf_result(&b);
}

/* One component of the device discovery: platform, name, unique id. The caller adds the rest
 * and closes it. */
static void component_begin(ha_buf_t *b, const ha_mqtt_topics_t *t, const char *id, const char *platform,
                            const char *name, bool first)
{
    buf_printf(b, "%s\"%s\":{\"p\":\"%s\",\"name\":\"%s\",\"uniq_id\":\"%s_%s\"", first ? "" : ",", id, platform,
               name, t->node_id, id);
}

static void state_field(ha_buf_t *b, const ha_mqtt_topics_t *t, const char *field)
{
    buf_printf(b, ",\"stat_t\":\"%s\",\"val_tpl\":\"{{ value_json.%s }}\"", t->state, field);
}

static void command_topic(ha_buf_t *b, const ha_mqtt_topics_t *t, const char *name)
{
    buf_printf(b, ",\"cmd_t\":\"" TOPIC_ROOT "%s" COMMAND_DIR "%s\"", t->node_id, name);
}

int ha_mqtt_discovery_payload(const ha_mqtt_topics_t *t, const char *sw_version, char *out, size_t size)
{
    ha_buf_t b;

    buf_init(&b, out, size);
    buf_printf(&b, "{\"dev\":{\"ids\":[\"%s\"],\"name\":\"Orbion clock\",\"mf\":\"Borys\","
                   "\"mdl\":\"Touch Clock ESP32-P4\",\"sw\":",
               t->node_id);
    buf_json_string(&b, sw_version);
    buf_printf(&b, "},\"o\":{\"name\":\"Orbion\",\"sw\":");
    buf_json_string(&b, sw_version);
    buf_printf(&b, "},\"avty_t\":\"%s\",\"cmps\":{", t->availability);

    component_begin(&b, t, "next_alarm", "sensor", "Next alarm", true);
    buf_printf(&b, ",\"dev_cla\":\"timestamp\",\"ic\":\"mdi:alarm\"");
    state_field(&b, t, "next_alarm");
    buf_printf(&b, "}");

    component_begin(&b, t, "alarm_ringing", "binary_sensor", "Alarm ringing", false);
    buf_printf(&b, ",\"ic\":\"mdi:alarm-light\"");
    state_field(&b, t, "ringing");
    buf_printf(&b, "}");

    component_begin(&b, t, "sunrise_active", "binary_sensor", "Sunrise", false);
    buf_printf(&b, ",\"ic\":\"mdi:weather-sunset-up\"");
    state_field(&b, t, "sunrise");
    buf_printf(&b, "}");

    component_begin(&b, t, "alarm", "event", "Alarm", false);
    buf_printf(&b, ",\"stat_t\":\"%s\",\"evt_typ\":[\"ringing\",\"snoozed\",\"stopped\",\"skipped\"]}", t->event);

    component_begin(&b, t, "snooze", "button", "Snooze", false);
    buf_printf(&b, ",\"ic\":\"mdi:alarm-snooze\"");
    command_topic(&b, t, "snooze");
    buf_printf(&b, "}");

    component_begin(&b, t, "stop_alarm", "button", "Stop alarm", false);
    buf_printf(&b, ",\"ic\":\"mdi:alarm-off\"");
    command_topic(&b, t, "stop_alarm");
    buf_printf(&b, "}");

    component_begin(&b, t, "skip_next_alarm", "button", "Skip next alarm", false);
    buf_printf(&b, ",\"ic\":\"mdi:debug-step-over\"");
    command_topic(&b, t, "skip_next_alarm");
    buf_printf(&b, "}");

    component_begin(&b, t, "brightness", "number", "Brightness", false);
    buf_printf(&b, ",\"ic\":\"mdi:brightness-6\",\"min\":0,\"max\":100,\"step\":1,\"unit_of_meas\":\"%%\","
                   "\"mode\":\"slider\"");
    state_field(&b, t, "brightness");
    command_topic(&b, t, "brightness");
    buf_printf(&b, "}");

    component_begin(&b, t, "face", "select", "Face", false);
    buf_printf(&b, ",\"ic\":\"mdi:clock-outline\"");
    state_field(&b, t, "face");
    command_topic(&b, t, "face");
    buf_printf(&b, ",\"ops\":[");
    for (int i = 0; i < face_catalog_visible_count(); i++) {
        buf_printf(&b, "%s", i > 0 ? "," : "");
        buf_json_string(&b, face_catalog_name(face_catalog_visible_index_to_id(i)));
    }
    buf_printf(&b, "]}");

    component_begin(&b, t, "wifi_signal", "sensor", "Wi-Fi signal", false);
    buf_printf(&b, ",\"dev_cla\":\"signal_strength\",\"unit_of_meas\":\"dBm\",\"stat_cla\":\"measurement\","
                   "\"ent_cat\":\"diagnostic\"");
    state_field(&b, t, "rssi");
    buf_printf(&b, "}");

    component_begin(&b, t, "ip_address", "sensor", "IP address", false);
    buf_printf(&b, ",\"ic\":\"mdi:ip-network\",\"ent_cat\":\"diagnostic\"");
    state_field(&b, t, "ip");
    buf_printf(&b, "}");

    buf_printf(&b, "}}");
    return buf_result(&b);
}

uint32_t ha_mqtt_alarm_events(const ha_mqtt_alarm_view_t *before, const ha_mqtt_alarm_view_t *after)
{
    uint32_t events = 0;

    if (!before->ringing && after->ringing) {
        events |= HA_MQTT_EVENT_RINGING;
    } else if (before->ringing && !after->ringing) {
        events |= after->snoozed ? HA_MQTT_EVENT_SNOOZED : HA_MQTT_EVENT_STOPPED;
    } else if (!after->ringing && before->snoozed && !after->snoozed) {
        events |= HA_MQTT_EVENT_STOPPED; /* a snooze called off (the banner's cancel, Stop) */
    }
    if (before->skips != after->skips) {
        events |= HA_MQTT_EVENT_SKIPPED;
    }
    return events;
}

const char *ha_mqtt_event_name(ha_mqtt_event_t event)
{
    switch (event) {
    case HA_MQTT_EVENT_RINGING:
        return "ringing";
    case HA_MQTT_EVENT_SNOOZED:
        return "snoozed";
    case HA_MQTT_EVENT_STOPPED:
        return "stopped";
    case HA_MQTT_EVENT_SKIPPED:
        return "skipped";
    default:
        return NULL;
    }
}

int ha_mqtt_event_payload(ha_mqtt_event_t event, char *out, size_t size)
{
    const char *name = ha_mqtt_event_name(event);
    ha_buf_t b;

    buf_init(&b, out, size);
    if (name == NULL) {
        return -1;
    }
    buf_printf(&b, "{\"event_type\":\"%s\"}", name);
    return buf_result(&b);
}

static bool equals(const char *text, size_t len, const char *expected)
{
    return len == strlen(expected) && memcmp(text, expected, len) == 0;
}

/* "42", "42.0" or "42.5" (Home Assistant sends a number as text): rounded, 0..100. */
static bool parse_percent(const char *payload, size_t len, uint8_t *value)
{
    uint32_t whole = 0;
    size_t i = 0;
    size_t digits = 0;
    bool round_up = false;

    while (i < len && payload[i] >= '0' && payload[i] <= '9') {
        if (++digits > 3) {
            return false;
        }
        whole = whole * 10U + (uint32_t)(payload[i] - '0');
        i++;
    }
    if (digits == 0) {
        return false;
    }
    if (i < len && payload[i] == '.') {
        i++;
        if (i >= len) {
            return false;
        }
        round_up = payload[i] >= '5' && payload[i] <= '9';
        while (i < len && payload[i] >= '0' && payload[i] <= '9') {
            i++;
        }
    }
    if (i != len) {
        return false;
    }
    whole += round_up ? 1U : 0U;
    if (whole > 100U) {
        return false;
    }
    *value = (uint8_t)whole;
    return true;
}

bool ha_mqtt_parse_command(const ha_mqtt_topics_t *topics,
                           const char *topic,
                           size_t topic_len,
                           const char *payload,
                           size_t payload_len,
                           ha_mqtt_command_t *command)
{
    char prefix[HA_MQTT_TOPIC_MAX];
    size_t prefix_len;
    const char *name;
    size_t name_len;

    if (topics == NULL || topic == NULL || command == NULL || (payload == NULL && payload_len > 0)) {
        return false;
    }
    command->type = HA_MQTT_COMMAND_NONE;
    command->value = 0;
    prefix_len = (size_t)snprintf(prefix, sizeof(prefix), TOPIC_ROOT "%s" COMMAND_DIR, topics->node_id);
    if (prefix_len >= sizeof(prefix) || topic_len <= prefix_len || memcmp(topic, prefix, prefix_len) != 0) {
        return false;
    }
    name = topic + prefix_len;
    name_len = topic_len - prefix_len;

    if (equals(name, name_len, "snooze") || equals(name, name_len, "stop_alarm") ||
        equals(name, name_len, "skip_next_alarm")) {
        if (!equals(payload, payload_len, "PRESS")) {
            return false;
        }
        command->type = equals(name, name_len, "snooze")       ? HA_MQTT_COMMAND_SNOOZE
                        : equals(name, name_len, "stop_alarm") ? HA_MQTT_COMMAND_STOP_ALARM
                                                               : HA_MQTT_COMMAND_SKIP_NEXT_ALARM;
        return true;
    }
    if (equals(name, name_len, "brightness")) {
        if (!parse_percent(payload, payload_len, &command->value)) {
            return false;
        }
        command->type = HA_MQTT_COMMAND_BRIGHTNESS;
        return true;
    }
    if (equals(name, name_len, "face")) {
        for (int i = 0; i < face_catalog_visible_count(); i++) {
            clock_face_id_t face = face_catalog_visible_index_to_id(i);

            if (equals(payload, payload_len, face_catalog_name(face))) {
                command->type = HA_MQTT_COMMAND_FACE;
                command->value = (uint8_t)face;
                return true;
            }
        }
        return false;
    }
    return false;
}

bool ha_mqtt_is_birth(const char *topic, size_t topic_len, const char *payload, size_t payload_len)
{
    return topic != NULL && payload != NULL && equals(topic, topic_len, HA_MQTT_STATUS_TOPIC) &&
           equals(payload, payload_len, HA_MQTT_ONLINE);
}
