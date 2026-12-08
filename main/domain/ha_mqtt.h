#pragma once

/*
 * Home Assistant over MQTT: the topics, the payloads and the commands, as pure functions.
 *
 * The clock is one device in Home Assistant, announced with device-based discovery (one
 * retained message on homeassistant/device/<node>/config). Its state is one JSON message on
 * orbion/<node>/state; the entities read their field with a value template. Commands come in
 * on orbion/<node>/cmd/<name>. The MQTT client itself is in main/home_assistant.c.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "domain/app_settings_types.h"

#define HA_MQTT_NODE_ID_MAX 16 /* "orbion_" and six hex digits */
#define HA_MQTT_TOPIC_MAX 64
#define HA_MQTT_URI_MAX 96
#define HA_MQTT_STATE_MAX 320
#define HA_MQTT_DISCOVERY_MAX 4096
#define HA_MQTT_EVENT_MAX 48

/* Home Assistant's birth and last-will topic: "online" when it (re)starts. */
#define HA_MQTT_STATUS_TOPIC "homeassistant/status"
#define HA_MQTT_ONLINE "online"
#define HA_MQTT_OFFLINE "offline"

typedef struct {
    char node_id[HA_MQTT_NODE_ID_MAX];
    char availability[HA_MQTT_TOPIC_MAX]; /* orbion/<node>/availability: online / offline, retained */
    char state[HA_MQTT_TOPIC_MAX];        /* orbion/<node>/state: the JSON state */
    char event[HA_MQTT_TOPIC_MAX];        /* orbion/<node>/event: {"event_type": ...} */
    char commands[HA_MQTT_TOPIC_MAX];     /* orbion/<node>/cmd/+: what to subscribe to */
    char discovery[HA_MQTT_TOPIC_MAX];    /* homeassistant/device/<node>/config */
} ha_mqtt_topics_t;

/* "orbion_" and the last three bytes of the MAC in hex. */
void ha_mqtt_node_id(const uint8_t mac[6], char *out, size_t size);
void ha_mqtt_topics_init(ha_mqtt_topics_t *topics, const char *node_id);

/* The broker URI from what was typed: "mqtt://<host>:<port>", or mqtts:// when the host was
 * typed with that prefix. False when there is no usable host (empty, spaces, a path). */
bool ha_mqtt_broker_uri(const home_assistant_settings_t *config, char *out, size_t size);
/* A port typed on the clock: 1..65535, digits only. */
bool ha_mqtt_parse_port(const char *text, uint16_t *port);

/* What the clock reports. */
typedef struct {
    time_t next_alarm; /* 0: none */
    bool ringing;
    bool sunrise;
    uint8_t brightness; /* the quick sheet's slider percent (0..100) */
    clock_face_id_t face;
    bool wifi_connected;
    int rssi;
    char ip[16];
} ha_mqtt_state_t;

void ha_mqtt_state_from(const app_runtime_state_t *runtime, const app_settings_t *settings, ha_mqtt_state_t *state);
bool ha_mqtt_state_equal(const ha_mqtt_state_t *a, const ha_mqtt_state_t *b);
/* Each returns the length written, or -1 when it did not fit. */
int ha_mqtt_state_payload(const ha_mqtt_state_t *state, char *out, size_t size);
int ha_mqtt_discovery_payload(const ha_mqtt_topics_t *topics, const char *sw_version, char *out, size_t size);

/* The alarm event entity: what happened between two looks at the alarm. */
typedef enum {
    HA_MQTT_EVENT_RINGING = 1U << 0,
    HA_MQTT_EVENT_SNOOZED = 1U << 1,
    HA_MQTT_EVENT_STOPPED = 1U << 2,
    HA_MQTT_EVENT_SKIPPED = 1U << 3,
} ha_mqtt_event_t;

#define HA_MQTT_EVENT_ALL 0x0FU

typedef struct {
    bool ringing;
    bool snoozed;
    uint8_t skips; /* app_state_t's count of skipped alarms */
} ha_mqtt_alarm_view_t;

uint32_t ha_mqtt_alarm_events(const ha_mqtt_alarm_view_t *before, const ha_mqtt_alarm_view_t *after);
const char *ha_mqtt_event_name(ha_mqtt_event_t event);
int ha_mqtt_event_payload(ha_mqtt_event_t event, char *out, size_t size);

typedef enum {
    HA_MQTT_COMMAND_NONE = 0,
    HA_MQTT_COMMAND_SNOOZE,
    HA_MQTT_COMMAND_STOP_ALARM,
    HA_MQTT_COMMAND_SKIP_NEXT_ALARM,
    HA_MQTT_COMMAND_BRIGHTNESS, /* value: slider percent 0..100 */
    HA_MQTT_COMMAND_FACE,       /* value: clock_face_id_t, an enabled face */
} ha_mqtt_command_type_t;

typedef struct {
    ha_mqtt_command_type_t type;
    uint8_t value;
} ha_mqtt_command_t;

/* A message on the command topics. Topic and payload are not NUL-terminated. False for
 * anything that is not a well-formed command (unknown name, a bad number, a face not in the
 * carousel). */
bool ha_mqtt_parse_command(const ha_mqtt_topics_t *topics,
                           const char *topic,
                           size_t topic_len,
                           const char *payload,
                           size_t payload_len,
                           ha_mqtt_command_t *command);
/* Home Assistant's birth message: the discovery and the state are sent again. */
bool ha_mqtt_is_birth(const char *topic, size_t topic_len, const char *payload, size_t payload_len);
