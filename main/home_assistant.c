#include "home_assistant.h"

#include <stdio.h>
#include <string.h>

#include "app_version.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mqtt_client.h"

/*
 * Two tasks, neither of them the UI's:
 *
 *   ha_mqtt    (ours, stack in PSRAM) starts, stops and restarts the client when the settings
 *              change, and publishes: the discovery and availability on each connection and on
 *              Home Assistant's birth message, the state when it changes and every minute, the
 *              alarm events. esp-mqtt holds its lock through a connect (up to 10 s), so nothing
 *              of this may run on the controller's thread.
 *   mqtt_task  (esp-mqtt's, internal RAM) runs the connection and the event handler below,
 *              which only records the status and queues the commands it receives.
 *
 * The controller hands its state over in home_assistant_tick and takes the commands back in
 * home_assistant_take_command, both on its own thread, under s_ha.lock or through the queue.
 * The password is passed to esp-mqtt and nowhere else: it is never logged.
 */

#define HA_TASK_STACK_BYTES 6144
#define HA_MQTT_TASK_STACK_PLAIN 5120
#define HA_MQTT_TASK_STACK_TLS 8192
#define HA_COMMAND_QUEUE_LEN 8
#define HA_STATE_REFRESH_MS 60000
#define HA_RECONNECT_MS 10000
#define HA_RETRY_MS 30000

typedef struct {
    SemaphoreHandle_t lock;
    QueueHandle_t commands;
    TaskHandle_t task;
    bool initialized;
    ha_mqtt_topics_t topics; /* set at init, read-only after */
    char *buffer;            /* the ha_mqtt task's payloads, in PSRAM */

    /* Under lock: from the controller. */
    home_assistant_settings_t config;
    uint32_t config_gen;
    bool wifi_connected;
    ha_mqtt_state_t state;
    bool state_valid;
    uint32_t events;
    /* Under lock: from the client. */
    esp_mqtt_client_handle_t client;
    bool connected;
    bool announce; /* send the discovery, availability and state again */
    home_assistant_status_t status;
} home_assistant_t;

static const char *TAG = "home_assistant";
static home_assistant_t s_ha;

static bool same_config(const home_assistant_settings_t *a, const home_assistant_settings_t *b)
{
    return a->enabled == b->enabled && a->port == b->port && strcmp(a->host, b->host) == 0 &&
           strcmp(a->username, b->username) == 0 && strcmp(a->password, b->password) == 0;
}

/* What the settings alone say the status is, before the client has said anything. */
static home_assistant_status_t status_for_config(const home_assistant_settings_t *config)
{
    char uri[HA_MQTT_URI_MAX];

    if (!config->enabled) {
        return HOME_ASSISTANT_STATUS_OFF;
    }
    if (!ha_mqtt_broker_uri(config, uri, sizeof(uri))) {
        return HOME_ASSISTANT_STATUS_NO_BROKER;
    }
    return HOME_ASSISTANT_STATUS_CONNECTING;
}

static void notify_task(void)
{
    if (s_ha.task != NULL) {
        xTaskNotifyGive(s_ha.task);
    }
}

/* --- esp-mqtt's task ------------------------------------------------------------------- */

static void handle_data(const esp_mqtt_event_t *event)
{
    ha_mqtt_command_t command;

    /* Commands are a few bytes: a message in pieces is none of ours. */
    if (event->current_data_offset != 0 || event->data_len != event->total_data_len || event->topic_len <= 0) {
        return;
    }
    if (ha_mqtt_is_birth(event->topic, (size_t)event->topic_len, event->data, (size_t)event->data_len)) {
        ESP_LOGI(TAG, "Home Assistant came online: announcing again");
        xSemaphoreTake(s_ha.lock, portMAX_DELAY);
        s_ha.announce = true;
        xSemaphoreGive(s_ha.lock);
        notify_task();
        return;
    }
    if (!ha_mqtt_parse_command(&s_ha.topics, event->topic, (size_t)event->topic_len, event->data,
                               (size_t)event->data_len, &command)) {
        ESP_LOGW(TAG, "Ignored a message on %.*s", event->topic_len, event->topic);
        return;
    }
    if (xQueueSend(s_ha.commands, &command, 0) != pdTRUE) {
        ESP_LOGW(TAG, "Command queue full: one dropped");
    }
}

static void mqtt_event_handler(void *arg, esp_event_base_t base, int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = (esp_mqtt_event_handle_t)event_data;
    bool current;

    (void)arg;
    (void)base;
    xSemaphoreTake(s_ha.lock, portMAX_DELAY);
    current = event->client == s_ha.client;
    xSemaphoreGive(s_ha.lock);
    if (!current) {
        return;
    }

    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "Connected to the broker");
        esp_mqtt_client_subscribe(event->client, s_ha.topics.commands, 0);
        esp_mqtt_client_subscribe(event->client, HA_MQTT_STATUS_TOPIC, 0);
        xSemaphoreTake(s_ha.lock, portMAX_DELAY);
        s_ha.connected = true;
        s_ha.announce = true;
        s_ha.status = HOME_ASSISTANT_STATUS_CONNECTED;
        xSemaphoreGive(s_ha.lock);
        notify_task();
        break;
    case MQTT_EVENT_DISCONNECTED:
        xSemaphoreTake(s_ha.lock, portMAX_DELAY);
        if (s_ha.connected) {
            ESP_LOGW(TAG, "Disconnected from the broker");
            s_ha.status = HOME_ASSISTANT_STATUS_CONNECTING;
        }
        s_ha.connected = false;
        xSemaphoreGive(s_ha.lock);
        break;
    case MQTT_EVENT_ERROR:
        if (event->error_handle == NULL) {
            break;
        }
        xSemaphoreTake(s_ha.lock, portMAX_DELAY);
        if (event->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
            if (s_ha.status != HOME_ASSISTANT_STATUS_REFUSED) {
                ESP_LOGW(TAG, "The broker refused the connection (code %d)",
                         (int)event->error_handle->connect_return_code);
            }
            s_ha.status = HOME_ASSISTANT_STATUS_REFUSED;
        } else if (event->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
            if (s_ha.status != HOME_ASSISTANT_STATUS_UNREACHABLE) {
                ESP_LOGW(TAG, "Can't reach the broker (%s)",
                         esp_err_to_name(event->error_handle->esp_tls_last_esp_err));
            }
            s_ha.status = HOME_ASSISTANT_STATUS_UNREACHABLE;
        }
        xSemaphoreGive(s_ha.lock);
        break;
    case MQTT_EVENT_DATA:
        handle_data(event);
        break;
    default:
        break;
    }
}

/* --- The ha_mqtt task ------------------------------------------------------------------ */

typedef struct {
    home_assistant_settings_t config; /* as the client was started with */
    uint32_t gen;
    bool started;
    int64_t retry_ms; /* a client that could not be made is tried again from then */
    ha_mqtt_state_t published;
    bool published_valid;
    int64_t published_ms;
    bool stack_logged;
} ha_task_state_t;

static void publish(esp_mqtt_client_handle_t client, const char *topic, const char *payload, int qos, bool retain)
{
    if (esp_mqtt_client_publish(client, topic, payload, (int)strlen(payload), qos, retain ? 1 : 0) < 0) {
        ESP_LOGW(TAG, "Publish to %s failed", topic);
    }
}

static void stop_client(ha_task_state_t *t)
{
    esp_mqtt_client_handle_t client;
    bool connected;

    /* Forgotten first: the events of its stop must not touch the status the new settings
     * set. */
    xSemaphoreTake(s_ha.lock, portMAX_DELAY);
    client = s_ha.client;
    connected = s_ha.connected;
    s_ha.client = NULL;
    s_ha.connected = false;
    s_ha.announce = false;
    xSemaphoreGive(s_ha.lock);
    if (client == NULL) {
        return;
    }
    /* A clean disconnect sends no last will: say "offline" first. */
    if (connected) {
        publish(client, s_ha.topics.availability, HA_MQTT_OFFLINE, 0, true);
    }
    esp_mqtt_client_stop(client);
    esp_mqtt_client_destroy(client);
    t->started = false;
    t->published_valid = false;
    ESP_LOGI(TAG, "Client stopped");
}

static void start_client(ha_task_state_t *t)
{
    char uri[HA_MQTT_URI_MAX];
    esp_mqtt_client_config_t config = {0};
    esp_mqtt_client_handle_t client;
    bool tls;

    if (!ha_mqtt_broker_uri(&t->config, uri, sizeof(uri))) {
        return;
    }
    tls = strncmp(uri, "mqtts://", 8) == 0;
    config.broker.address.uri = uri;
    if (tls) {
        config.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
    }
    config.credentials.client_id = s_ha.topics.node_id;
    config.credentials.username = t->config.username[0] != '\0' ? t->config.username : NULL;
    config.credentials.authentication.password = t->config.password[0] != '\0' ? t->config.password : NULL;
    config.session.last_will.topic = s_ha.topics.availability;
    config.session.last_will.msg = HA_MQTT_OFFLINE;
    config.session.last_will.qos = 1;
    config.session.last_will.retain = 1;
    config.session.keepalive = 60;
    config.network.reconnect_timeout_ms = HA_RECONNECT_MS;
    config.task.stack_size = tls ? HA_MQTT_TASK_STACK_TLS : HA_MQTT_TASK_STACK_PLAIN;
    config.buffer.size = 1024;

    t->retry_ms = esp_timer_get_time() / 1000 + HA_RETRY_MS;
    client = esp_mqtt_client_init(&config);
    if (client == NULL) {
        ESP_LOGE(TAG, "Client init failed");
        xSemaphoreTake(s_ha.lock, portMAX_DELAY);
        s_ha.status = HOME_ASSISTANT_STATUS_UNREACHABLE;
        xSemaphoreGive(s_ha.lock);
        return;
    }
    esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    xSemaphoreTake(s_ha.lock, portMAX_DELAY);
    s_ha.client = client;
    s_ha.connected = false;
    xSemaphoreGive(s_ha.lock);
    ESP_LOGI(TAG, "Connecting to %s as %s%s", uri, s_ha.topics.node_id,
             t->config.username[0] != '\0' ? " with a login" : "");
    if (esp_mqtt_client_start(client) != ESP_OK) {
        ESP_LOGE(TAG, "Client start failed");
        xSemaphoreTake(s_ha.lock, portMAX_DELAY);
        s_ha.client = NULL;
        s_ha.status = HOME_ASSISTANT_STATUS_UNREACHABLE;
        xSemaphoreGive(s_ha.lock);
        esp_mqtt_client_destroy(client);
        return;
    }
    t->started = true;
}

static void announce(esp_mqtt_client_handle_t client)
{
    if (ha_mqtt_discovery_payload(&s_ha.topics, TOUCH_CLOCK_FIRMWARE_VERSION, s_ha.buffer, HA_MQTT_DISCOVERY_MAX) < 0) {
        ESP_LOGE(TAG, "Discovery payload too long");
        return;
    }
    publish(client, s_ha.topics.discovery, s_ha.buffer, 0, true);
    publish(client, s_ha.topics.availability, HA_MQTT_ONLINE, 1, true);
}

static void publish_events(esp_mqtt_client_handle_t client, uint32_t events)
{
    char payload[HA_MQTT_EVENT_MAX];

    for (uint32_t bit = 1; bit <= HA_MQTT_EVENT_ALL; bit <<= 1) {
        if ((events & bit) != 0 && ha_mqtt_event_payload((ha_mqtt_event_t)bit, payload, sizeof(payload)) > 0) {
            ESP_LOGI(TAG, "Alarm event: %s", ha_mqtt_event_name((ha_mqtt_event_t)bit));
            publish(client, s_ha.topics.event, payload, 0, false);
        }
    }
}

static void ha_task(void *arg)
{
    ha_task_state_t t = {0};

    (void)arg;
    for (;;) {
        home_assistant_settings_t config;
        uint32_t gen;
        bool wifi;
        ha_mqtt_state_t state;
        bool state_valid;
        uint32_t events;
        bool redo;
        bool connected;
        esp_mqtt_client_handle_t client;
        int64_t now_ms;

        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));

        xSemaphoreTake(s_ha.lock, portMAX_DELAY);
        gen = s_ha.config_gen;
        config = s_ha.config;
        wifi = s_ha.wifi_connected;
        state = s_ha.state;
        state_valid = s_ha.state_valid;
        events = s_ha.events;
        s_ha.events = 0;
        xSemaphoreGive(s_ha.lock);

        if (gen != t.gen) {
            stop_client(&t);
            t.config = config;
            t.gen = gen;
            t.retry_ms = 0;
        }
        memset(&config, 0, sizeof(config)); /* the task keeps one copy of the login, in t */
        /* Started once the network is up; esp-mqtt reconnects by itself after that. */
        if (!t.started && t.config.enabled && wifi && esp_timer_get_time() / 1000 >= t.retry_ms) {
            start_client(&t);
        }

        xSemaphoreTake(s_ha.lock, portMAX_DELAY);
        client = s_ha.client;
        connected = s_ha.connected;
        redo = s_ha.announce;
        s_ha.announce = false;
        xSemaphoreGive(s_ha.lock);
        if (client == NULL || !connected) {
            continue; /* the events of a clock not connected are not kept */
        }

        now_ms = esp_timer_get_time() / 1000;
        if (redo) {
            announce(client);
            t.published_valid = false;
        }
        if (state_valid && (!t.published_valid || !ha_mqtt_state_equal(&state, &t.published) ||
                            now_ms - t.published_ms >= HA_STATE_REFRESH_MS)) {
            if (ha_mqtt_state_payload(&state, s_ha.buffer, HA_MQTT_STATE_MAX) > 0) {
                publish(client, s_ha.topics.state, s_ha.buffer, 0, true);
                t.published = state;
                t.published_valid = true;
                t.published_ms = now_ms;
            }
        }
        publish_events(client, events);
        if (!t.stack_logged) {
            /* For the stack budget (docs/performance_audit.md): what is left after a connect. */
            t.stack_logged = true;
            ESP_LOGI(TAG, "Stack left: ha_mqtt %u bytes", (unsigned)uxTaskGetStackHighWaterMark(NULL));
        }
    }
}

/* --- The controller's side ------------------------------------------------------------- */

esp_err_t home_assistant_init(void)
{
    uint8_t mac[6] = {0};
    char node_id[HA_MQTT_NODE_ID_MAX];

    memset(&s_ha, 0, sizeof(s_ha));
    if (esp_read_mac(mac, ESP_MAC_BASE) != ESP_OK && esp_efuse_mac_get_default(mac) != ESP_OK) {
        return ESP_FAIL;
    }
    ha_mqtt_node_id(mac, node_id, sizeof(node_id));
    ha_mqtt_topics_init(&s_ha.topics, node_id);
    s_ha.lock = xSemaphoreCreateMutex();
    s_ha.commands = xQueueCreate(HA_COMMAND_QUEUE_LEN, sizeof(ha_mqtt_command_t));
    s_ha.buffer = heap_caps_malloc(HA_MQTT_DISCOVERY_MAX, MALLOC_CAP_SPIRAM);
    if (s_ha.lock == NULL || s_ha.commands == NULL || s_ha.buffer == NULL) {
        return ESP_ERR_NO_MEM;
    }
    s_ha.config.port = HOME_ASSISTANT_DEFAULT_PORT;
    /* Its stack in PSRAM: it never writes flash. */
    if (xTaskCreateWithCaps(ha_task, "ha_mqtt", HA_TASK_STACK_BYTES, NULL, tskIDLE_PRIORITY + 3, &s_ha.task,
                            MALLOC_CAP_SPIRAM) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    s_ha.initialized = true;
    ESP_LOGI(TAG, "Ready as %s", node_id);
    return ESP_OK;
}

void home_assistant_tick(const app_runtime_state_t *runtime, const app_settings_t *settings, uint32_t events,
                         time_t now)
{
    ha_mqtt_state_t state;
    bool wake;

    (void)now;
    if (!s_ha.initialized || runtime == NULL || settings == NULL) {
        return;
    }
    xSemaphoreTake(s_ha.lock, portMAX_DELAY);
    if (!same_config(&s_ha.config, &settings->home_assistant)) {
        s_ha.config = settings->home_assistant;
        s_ha.config_gen++;
        s_ha.status = status_for_config(&s_ha.config);
        wake = true;
    } else {
        wake = false;
    }
    if (!s_ha.config.enabled && s_ha.client == NULL) {
        s_ha.state_valid = false;
        xSemaphoreGive(s_ha.lock);
        if (wake) {
            notify_task();
        }
        return;
    }
    xSemaphoreGive(s_ha.lock);

    ha_mqtt_state_from(runtime, settings, &state);
    xSemaphoreTake(s_ha.lock, portMAX_DELAY);
    if (s_ha.wifi_connected != runtime->wifi_connected) {
        s_ha.wifi_connected = runtime->wifi_connected;
        wake = true;
    }
    if (!s_ha.state_valid || !ha_mqtt_state_equal(&state, &s_ha.state)) {
        s_ha.state = state;
        s_ha.state_valid = true;
        wake = true;
    }
    if (events != 0) {
        s_ha.events |= events;
        wake = true;
    }
    xSemaphoreGive(s_ha.lock);
    if (wake) {
        notify_task();
    }
}

bool home_assistant_take_command(ha_mqtt_command_t *command)
{
    return s_ha.initialized && command != NULL && xQueueReceive(s_ha.commands, command, 0) == pdTRUE;
}

void home_assistant_snapshot(app_runtime_state_t *runtime)
{
    if (!s_ha.initialized || runtime == NULL) {
        return;
    }
    xSemaphoreTake(s_ha.lock, portMAX_DELAY);
    runtime->home_assistant_status = (uint8_t)s_ha.status;
    xSemaphoreGive(s_ha.lock);
}
