#include <string.h>

#include "domain/brightness_policy.h"
#include "domain/face_catalog.h"
#include "domain/ha_mqtt.h"
#include "domain/settings_policy.h"
#include "test_support.h"

/* Braces and brackets balance outside strings, and every string ends: enough to catch a
 * payload cut short or a missing comma's neighbour. */
static bool json_balanced(const char *text)
{
    int depth = 0;
    bool in_string = false;

    for (const char *c = text; *c != '\0'; c++) {
        if (in_string) {
            if (*c == '\\') {
                c++;
                if (*c == '\0') {
                    return false;
                }
            } else if (*c == '"') {
                in_string = false;
            }
            continue;
        }
        if (*c == '"') {
            in_string = true;
        } else if (*c == '{' || *c == '[') {
            depth++;
        } else if (*c == '}' || *c == ']') {
            if (--depth < 0) {
                return false;
            }
        }
    }
    return depth == 0 && !in_string;
}

static ha_mqtt_topics_t make_topics(void)
{
    const uint8_t mac[6] = {0x10, 0x20, 0x30, 0xa1, 0xb2, 0xc3};
    char node[HA_MQTT_NODE_ID_MAX];
    ha_mqtt_topics_t topics;

    ha_mqtt_node_id(mac, node, sizeof(node));
    ha_mqtt_topics_init(&topics, node);
    return topics;
}

static int test_node_id_and_topics(void)
{
    ha_mqtt_topics_t t = make_topics();

    EXPECT_STR_EQ("orbion_a1b2c3", t.node_id);
    EXPECT_STR_EQ("orbion/orbion_a1b2c3/availability", t.availability);
    EXPECT_STR_EQ("orbion/orbion_a1b2c3/state", t.state);
    EXPECT_STR_EQ("orbion/orbion_a1b2c3/event", t.event);
    EXPECT_STR_EQ("orbion/orbion_a1b2c3/cmd/+", t.commands);
    EXPECT_STR_EQ("homeassistant/device/orbion_a1b2c3/config", t.discovery);
    return 0;
}

static int test_broker_uri(void)
{
    home_assistant_settings_t c = {0};
    char uri[HA_MQTT_URI_MAX];

    c.port = 1883;
    EXPECT_FALSE(ha_mqtt_broker_uri(&c, uri, sizeof(uri)));
    EXPECT_STR_EQ("", uri);
    snprintf(c.host, sizeof(c.host), "192.0.2.10");
    EXPECT_TRUE(ha_mqtt_broker_uri(&c, uri, sizeof(uri)));
    EXPECT_STR_EQ("mqtt://192.0.2.10:1883", uri);
    snprintf(c.host, sizeof(c.host), "  homeassistant.local/ ");
    c.port = 1884;
    EXPECT_TRUE(ha_mqtt_broker_uri(&c, uri, sizeof(uri)));
    EXPECT_STR_EQ("mqtt://homeassistant.local:1884", uri);
    snprintf(c.host, sizeof(c.host), "mqtts://broker.example.org");
    c.port = 8883;
    EXPECT_TRUE(ha_mqtt_broker_uri(&c, uri, sizeof(uri)));
    EXPECT_STR_EQ("mqtts://broker.example.org:8883", uri);
    snprintf(c.host, sizeof(c.host), "mqtt://ha-box");
    c.port = 0;
    EXPECT_TRUE(ha_mqtt_broker_uri(&c, uri, sizeof(uri)));
    EXPECT_STR_EQ("mqtt://ha-box:1883", uri);
    /* Not a host: spaces inside, a path, a port typed into the host, another scheme. */
    snprintf(c.host, sizeof(c.host), "my broker");
    EXPECT_FALSE(ha_mqtt_broker_uri(&c, uri, sizeof(uri)));
    snprintf(c.host, sizeof(c.host), "host/path");
    EXPECT_FALSE(ha_mqtt_broker_uri(&c, uri, sizeof(uri)));
    snprintf(c.host, sizeof(c.host), "host:1883");
    EXPECT_FALSE(ha_mqtt_broker_uri(&c, uri, sizeof(uri)));
    snprintf(c.host, sizeof(c.host), "http://host");
    EXPECT_FALSE(ha_mqtt_broker_uri(&c, uri, sizeof(uri)));
    snprintf(c.host, sizeof(c.host), "mqtt://");
    EXPECT_FALSE(ha_mqtt_broker_uri(&c, uri, sizeof(uri)));
    /* Too small a buffer is a failure, not a cut URI. */
    snprintf(c.host, sizeof(c.host), "192.0.2.10");
    EXPECT_FALSE(ha_mqtt_broker_uri(&c, uri, 12));
    return 0;
}

static int test_parse_port(void)
{
    uint16_t port = 0;

    EXPECT_TRUE(ha_mqtt_parse_port("1883", &port));
    EXPECT_EQ_INT(1883, port);
    EXPECT_TRUE(ha_mqtt_parse_port("65535", &port));
    EXPECT_EQ_INT(65535, port);
    EXPECT_FALSE(ha_mqtt_parse_port("0", &port));
    EXPECT_FALSE(ha_mqtt_parse_port("65536", &port));
    EXPECT_FALSE(ha_mqtt_parse_port("", &port));
    EXPECT_FALSE(ha_mqtt_parse_port("18 83", &port));
    EXPECT_FALSE(ha_mqtt_parse_port("-1", &port));
    EXPECT_FALSE(ha_mqtt_parse_port("000001", &port));
    EXPECT_EQ_INT(65535, port);
    return 0;
}

static int test_state_payload(void)
{
    app_settings_t settings;
    app_runtime_state_t runtime = {0};
    ha_mqtt_state_t state;
    ha_mqtt_state_t other;
    char out[HA_MQTT_STATE_MAX];

    settings_policy_set_defaults(&settings);
    settings.base_brightness = brightness_policy_ui_to_hw(40);
    settings.night_mode.brightness = brightness_policy_ui_to_hw(10);
    settings.current_face = CLOCK_FACE_MODERN_SILVER;
    runtime.next_alarm_epoch = make_utc_time(2026, 10, 28, 6, 30, 0);
    runtime.wifi_connected = true;
    runtime.wifi_rssi = -61;
    snprintf(runtime.wifi_ip, sizeof(runtime.wifi_ip), "192.0.2.50");

    ha_mqtt_state_from(&runtime, &settings, &state);
    EXPECT_EQ_INT(40, state.brightness);
    EXPECT_TRUE(ha_mqtt_state_payload(&state, out, sizeof(out)) > 0);
    EXPECT_STR_EQ("{\"next_alarm\":\"2026-10-28T06:30:00+00:00\",\"ringing\":\"OFF\",\"sunrise\":\"OFF\","
                  "\"brightness\":40,\"face\":\"Modern Silver\",\"rssi\":-61,\"ip\":\"192.0.2.50\"}",
                  out);

    /* At night the slider is the night brightness (or tonight's override of it). */
    runtime.in_night_mode = true;
    ha_mqtt_state_from(&runtime, &settings, &other);
    EXPECT_EQ_INT(10, other.brightness);
    EXPECT_FALSE(ha_mqtt_state_equal(&state, &other));
    runtime.night_brightness_override_active = true;
    runtime.night_brightness_override = brightness_policy_ui_to_hw(25);
    ha_mqtt_state_from(&runtime, &settings, &other);
    EXPECT_EQ_INT(brightness_policy_hw_to_ui(brightness_policy_ui_to_hw(25)), other.brightness);

    /* No alarm, ringing, no network: nulls Home Assistant reads as unknown. */
    runtime.next_alarm_epoch = 0;
    runtime.alarm_ringing = true;
    runtime.sunrise_active = true;
    runtime.wifi_connected = false;
    ha_mqtt_state_from(&runtime, &settings, &other);
    EXPECT_TRUE(ha_mqtt_state_payload(&other, out, sizeof(out)) > 0);
    EXPECT_STR_EQ("{\"next_alarm\":null,\"ringing\":\"ON\",\"sunrise\":\"ON\",\"brightness\":26,"
                  "\"face\":\"Modern Silver\",\"rssi\":null,\"ip\":null}",
                  out);
    EXPECT_TRUE(json_balanced(out));

    ha_mqtt_state_from(&runtime, &settings, &state);
    EXPECT_TRUE(ha_mqtt_state_equal(&state, &other));
    EXPECT_EQ_INT(-1, ha_mqtt_state_payload(&state, out, 40));
    return 0;
}

static int test_discovery_payload(void)
{
    ha_mqtt_topics_t t = make_topics();
    char out[HA_MQTT_DISCOVERY_MAX];
    char small[512];
    int len = ha_mqtt_discovery_payload(&t, "1.2-\"q\"", out, sizeof(out));
    static const char *const expected[] = {
        "\"dev\":{\"ids\":[\"orbion_a1b2c3\"],\"name\":\"Orbion clock\",\"mf\":\"Borys\","
        "\"mdl\":\"Touch Clock ESP32-P4\",\"sw\":\"1.2-\\\"q\\\"\"}",
        "\"o\":{\"name\":\"Orbion\",\"sw\":\"1.2-\\\"q\\\"\"}",
        "\"avty_t\":\"orbion/orbion_a1b2c3/availability\"",
        "\"next_alarm\":{\"p\":\"sensor\",\"name\":\"Next alarm\",\"uniq_id\":\"orbion_a1b2c3_next_alarm\","
        "\"dev_cla\":\"timestamp\"",
        "\"val_tpl\":\"{{ value_json.next_alarm }}\"",
        "\"alarm_ringing\":{\"p\":\"binary_sensor\"",
        "\"sunrise_active\":{\"p\":\"binary_sensor\"",
        "\"alarm\":{\"p\":\"event\",\"name\":\"Alarm\",\"uniq_id\":\"orbion_a1b2c3_alarm\","
        "\"stat_t\":\"orbion/orbion_a1b2c3/event\",\"evt_typ\":[\"ringing\",\"snoozed\",\"stopped\",\"skipped\"]}",
        "\"cmd_t\":\"orbion/orbion_a1b2c3/cmd/snooze\"",
        "\"cmd_t\":\"orbion/orbion_a1b2c3/cmd/stop_alarm\"",
        "\"cmd_t\":\"orbion/orbion_a1b2c3/cmd/skip_next_alarm\"",
        "\"brightness\":{\"p\":\"number\"",
        "\"min\":0,\"max\":100,\"step\":1,\"unit_of_meas\":\"%\",\"mode\":\"slider\"",
        "\"cmd_t\":\"orbion/orbion_a1b2c3/cmd/brightness\"",
        "\"ops\":[\"Digital\",\"Matrix\",\"Wharton\",\"Sternglas\",\"Avenir\",\"Modern Silver\",\"Ember\","
        "\"Nocturne\",\"Filament\"]",
        "\"wifi_signal\":{\"p\":\"sensor\"",
        "\"dev_cla\":\"signal_strength\",\"unit_of_meas\":\"dBm\",\"stat_cla\":\"measurement\","
        "\"ent_cat\":\"diagnostic\"",
        "\"ip_address\":{\"p\":\"sensor\"",
    };

    EXPECT_TRUE(len > 0);
    EXPECT_EQ_INT((int)strlen(out), len);
    EXPECT_TRUE(json_balanced(out));
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        if (strstr(out, expected[i]) == NULL) {
            fprintf(stderr, "missing: %s\nin: %s\n", expected[i], out);
            return 1;
        }
    }
    /* Never a broker, user or password in what is announced. */
    EXPECT_TRUE(strstr(out, "mqtt://") == NULL);
    EXPECT_EQ_INT(-1, ha_mqtt_discovery_payload(&t, "1.2", small, sizeof(small)));
    return 0;
}

static int test_alarm_events(void)
{
    ha_mqtt_alarm_view_t idle = {.ringing = false, .snoozed = false, .skips = 0};
    ha_mqtt_alarm_view_t ringing = {.ringing = true, .snoozed = false, .skips = 0};
    ha_mqtt_alarm_view_t snoozed = {.ringing = false, .snoozed = true, .skips = 0};
    ha_mqtt_alarm_view_t skipped = {.ringing = false, .snoozed = false, .skips = 1};
    char out[HA_MQTT_EVENT_MAX];

    EXPECT_EQ_INT(0, ha_mqtt_alarm_events(&idle, &idle));
    EXPECT_EQ_INT(HA_MQTT_EVENT_RINGING, ha_mqtt_alarm_events(&idle, &ringing));
    EXPECT_EQ_INT(HA_MQTT_EVENT_SNOOZED, ha_mqtt_alarm_events(&ringing, &snoozed));
    EXPECT_EQ_INT(HA_MQTT_EVENT_STOPPED, ha_mqtt_alarm_events(&ringing, &idle));
    EXPECT_EQ_INT(HA_MQTT_EVENT_RINGING, ha_mqtt_alarm_events(&snoozed, &ringing)); /* the snooze ran out */
    EXPECT_EQ_INT(HA_MQTT_EVENT_STOPPED, ha_mqtt_alarm_events(&snoozed, &idle));   /* the snooze called off */
    EXPECT_EQ_INT(0, ha_mqtt_alarm_events(&snoozed, &snoozed));
    EXPECT_EQ_INT(HA_MQTT_EVENT_SKIPPED, ha_mqtt_alarm_events(&idle, &skipped));
    skipped.skips = 0;
    idle.skips = 255; /* the count wraps */
    EXPECT_EQ_INT(HA_MQTT_EVENT_SKIPPED, ha_mqtt_alarm_events(&idle, &skipped));

    EXPECT_TRUE(ha_mqtt_event_payload(HA_MQTT_EVENT_SNOOZED, out, sizeof(out)) > 0);
    EXPECT_STR_EQ("{\"event_type\":\"snoozed\"}", out);
    EXPECT_STR_EQ("skipped", ha_mqtt_event_name(HA_MQTT_EVENT_SKIPPED));
    EXPECT_EQ_INT(-1, ha_mqtt_event_payload((ha_mqtt_event_t)0, out, sizeof(out)));
    return 0;
}

static bool parse(const ha_mqtt_topics_t *t, const char *topic, const char *payload, ha_mqtt_command_t *cmd)
{
    return ha_mqtt_parse_command(t, topic, strlen(topic), payload, strlen(payload), cmd);
}

static int test_commands(void)
{
    ha_mqtt_topics_t t = make_topics();
    ha_mqtt_command_t cmd;

    EXPECT_TRUE(parse(&t, "orbion/orbion_a1b2c3/cmd/snooze", "PRESS", &cmd));
    EXPECT_EQ_INT(HA_MQTT_COMMAND_SNOOZE, cmd.type);
    EXPECT_TRUE(parse(&t, "orbion/orbion_a1b2c3/cmd/stop_alarm", "PRESS", &cmd));
    EXPECT_EQ_INT(HA_MQTT_COMMAND_STOP_ALARM, cmd.type);
    EXPECT_TRUE(parse(&t, "orbion/orbion_a1b2c3/cmd/skip_next_alarm", "PRESS", &cmd));
    EXPECT_EQ_INT(HA_MQTT_COMMAND_SKIP_NEXT_ALARM, cmd.type);
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/cmd/snooze", "press", &cmd));
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/cmd/snooze", "", &cmd));
    EXPECT_EQ_INT(HA_MQTT_COMMAND_NONE, cmd.type);

    EXPECT_TRUE(parse(&t, "orbion/orbion_a1b2c3/cmd/brightness", "42", &cmd));
    EXPECT_EQ_INT(HA_MQTT_COMMAND_BRIGHTNESS, cmd.type);
    EXPECT_EQ_INT(42, cmd.value);
    EXPECT_TRUE(parse(&t, "orbion/orbion_a1b2c3/cmd/brightness", "42.0", &cmd));
    EXPECT_EQ_INT(42, cmd.value);
    EXPECT_TRUE(parse(&t, "orbion/orbion_a1b2c3/cmd/brightness", "99.5", &cmd));
    EXPECT_EQ_INT(100, cmd.value);
    EXPECT_TRUE(parse(&t, "orbion/orbion_a1b2c3/cmd/brightness", "0", &cmd));
    EXPECT_EQ_INT(0, cmd.value);
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/cmd/brightness", "101", &cmd));
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/cmd/brightness", "100.5", &cmd));
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/cmd/brightness", "-1", &cmd));
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/cmd/brightness", "4x", &cmd));
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/cmd/brightness", "5.", &cmd));
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/cmd/brightness", "", &cmd));
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/cmd/brightness", "0042", &cmd));

    EXPECT_TRUE(parse(&t, "orbion/orbion_a1b2c3/cmd/face", "Modern Silver", &cmd));
    EXPECT_EQ_INT(HA_MQTT_COMMAND_FACE, cmd.type);
    EXPECT_EQ_INT(CLOCK_FACE_MODERN_SILVER, cmd.value);
    EXPECT_TRUE(parse(&t, "orbion/orbion_a1b2c3/cmd/face", "Filament", &cmd));
    EXPECT_EQ_INT(CLOCK_FACE_FILAMENT, cmd.value);
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/cmd/face", "Slava", &cmd)); /* disabled */
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/cmd/face", "modern silver", &cmd));

    /* Other devices, other topics, a bare prefix. */
    EXPECT_FALSE(parse(&t, "orbion/orbion_000000/cmd/snooze", "PRESS", &cmd));
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/cmd/", "PRESS", &cmd));
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/cmd/reboot", "PRESS", &cmd));
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/cmd/snooze/x", "PRESS", &cmd));
    EXPECT_FALSE(parse(&t, "orbion/orbion_a1b2c3/state", "PRESS", &cmd));
    /* Not NUL-terminated: only the lengths count. */
    EXPECT_TRUE(ha_mqtt_parse_command(&t, "orbion/orbion_a1b2c3/cmd/snoozeXX", 31, "PRESSXX", 5, &cmd));
    EXPECT_EQ_INT(HA_MQTT_COMMAND_SNOOZE, cmd.type);
    return 0;
}

static int test_birth(void)
{
    EXPECT_TRUE(ha_mqtt_is_birth("homeassistant/status", 20, "online", 6));
    EXPECT_FALSE(ha_mqtt_is_birth("homeassistant/status", 20, "offline", 7));
    EXPECT_FALSE(ha_mqtt_is_birth("homeassistant/statusx", 21, "online", 6));
    EXPECT_FALSE(ha_mqtt_is_birth("homeassistant/status", 20, NULL, 0));
    return 0;
}

int main(void)
{
    int (*const tests[])(void) = {
        test_node_id_and_topics, test_broker_uri, test_parse_port, test_state_payload,
        test_discovery_payload,  test_alarm_events, test_commands,  test_birth,
    };

    test_use_utc();
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
        int status = tests[i]();

        if (status != 0) {
            return status;
        }
    }
    return 0;
}
