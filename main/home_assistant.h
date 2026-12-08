#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "esp_err.h"

#include "domain/app_settings_types.h"
#include "domain/ha_mqtt.h"

/* Home Assistant over MQTT (esp-mqtt). Off until switched on in Settings › Other › Home
 * Assistant; the broker and login come from the settings in NVS. The client and its work run
 * in tasks of their own: these calls never wait on the network. */
esp_err_t home_assistant_init(void);
/* On the controller's tick: the settings, the clock's state and the alarm events since the
 * last tick (ha_mqtt_event_t bits). */
void home_assistant_tick(const app_runtime_state_t *runtime, const app_settings_t *settings, uint32_t events,
                         time_t now);
/* The next command received, false when none is waiting. */
bool home_assistant_take_command(ha_mqtt_command_t *command);
void home_assistant_snapshot(app_runtime_state_t *runtime);
