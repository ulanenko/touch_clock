# Operations

This is the public-safe operating guide for releases, OTA, and remote status.
It intentionally avoids real tokens, customer data, Wi-Fi credentials, and
private support notes.

## What Belongs Where

Public GitHub repository:

- Firmware source, backend source, partition table, public-safe runbooks.
- OTA manifest and test firmware binaries that are safe for public download.
- Placeholder examples for URLs, tokens, and device labels.

Private storage:

- Railway tokens and service variables.
- Customer/device mapping notes.
- Wi-Fi credentials and support context.
- Local `sdkconfig` values that contain telemetry URLs or tokens.

Use Railway variables for runtime secrets such as `CLOCK_STATUS_TOKEN`. Use a
password manager or a private internal note for long-lived operational notes.
If a local repo note is useful, create `docs/private_ops_notes.md`; it is
ignored by git. Do not commit that file.

## Public-Safe Rules

- Never commit `sdkconfig`; it may contain local telemetry URLs or tokens.
- Never put an MQTT broker address, username or password in source, Kconfig defaults, docs, tests or a
  binary. They are typed in on the clock and kept in its NVS only (see [Home Assistant](#home-assistant)).
- Never commit real `CLOCK_STATUS_TOKEN` values.
- Never publish an OTA binary that contains a private telemetry token.
- Treat public OTA binaries as customer-downloadable artifacts.
- Keep exact customer/device labels out of public docs unless they are intended
  to be public.
- Before pushing release artifacts, scan for known private values with `rg`.

Example scan:

```sh
rg -n "CLOCK_STATUS_TOKEN|CONFIG_TOUCH_CLOCK_TELEMETRY_TOKEN|your-real-token" \
  README.md docs backend main ota sdkconfig.defaults
```

## Current Firmware Release Model

The project uses an OTA-ready partition table on the 32 MB flash
([../partitions.csv](../partitions.csv)):

| Partition | Size | Holds |
|---|---|---|
| `nvs` | 24 KB (0x6000) | settings, alarms, the saved Wi-Fi network and the Home Assistant broker and login (namespace `clock`, [../main/app_settings.c](../main/app_settings.c)) |
| `phy_init` | 4 KB | radio calibration data |
| `otadata` | 8 KB | which app slot boots, and a new image's verify state |
| `ota_0`, `ota_1` | 8 MB each | the two app slots; an update writes the one not running |
| `storage` | 15 MB | SPIFFS; reserved: the firmware does not mount it today |

A firmware update rewrites only the inactive app slot and `otadata`; `nvs` is kept, so settings and
alarms survive an update. Erasing the whole flash (`idf.py erase-flash`) clears them, and the saved
Wi-Fi network with them.

The default OTA manifest URL is configured in
[../sdkconfig.defaults](../sdkconfig.defaults). Local builds may override this
through the untracked `sdkconfig`.

## Current Remote Status Model

The remote status backend lives in
[../backend/clock-status](../backend/clock-status). It accepts heartbeats from
clocks and serves a small dashboard.

Important current limitation:

- Public OTA builds should not embed telemetry tokens.
- A device that installs a public token-free OTA build will stop reporting
  status until telemetry is provisioned again.
- The durable fix is secure provisioning, for example a one-time setup flow
  that stores telemetry config in NVS, or a device-owner backend enrollment
  flow. Reflashing a private local build is acceptable for testing, but it is
  not a scalable customer workflow.

## Home Assistant

The clock talks to Home Assistant over MQTT, on the local network, both ways. It is off until it is
switched on on the clock; the HTTPS heartbeat and OTA are separate and unchanged.

### Setting it up

1. In Home Assistant, install an MQTT broker if there is none: Settings › Add-ons › Mosquitto broker
   (start it), then add the MQTT integration (Settings › Devices & services) if it is not offered.
2. Make a Home Assistant user for the clock (Settings › People › Users › Add user; the Users tab needs
   Advanced mode in your profile), for example `orbion`, with its own password and no admin rights. The
   Mosquitto add-on accepts Home Assistant's users as broker logins.
3. On the clock: Settings › Other › Home Assistant. Enter the broker (Home Assistant's IP address on the
   network; `mqtt://` is assumed, type `mqtts://` before the host for TLS, checked against the usual
   public certificate authorities), the port (1883, or 8883 for TLS), and that user's name and
   password. Switch Enabled on.
4. The line under Enabled says how it goes: Connecting…, Connected, Broker refused login (check the user
   and password), Can't reach broker (check the address, the port and that the broker runs). Names
   ending in `.local` are not resolved by the clock: use the IP address, or a name your router resolves.
5. In Home Assistant the clock appears as the device "Orbion clock" (Settings › Devices & services ›
   MQTT).

Switching it off sends "offline" and disconnects; the entities show as unavailable. To remove the device
from Home Assistant, delete it there (MQTT › Orbion clock › Delete).

### What the clock offers

`<node>` is `orbion_` and the last six hex digits of the clock's MAC address (in the client id too).

| Entity | Kind | Topic and value |
|---|---|---|
| Next alarm | sensor, timestamp | `orbion/<node>/state`, `next_alarm` (UTC, ISO 8601; unknown when none) |
| Alarm ringing | binary sensor | `orbion/<node>/state`, `ringing` |
| Sunrise | binary sensor | `orbion/<node>/state`, `sunrise` |
| Alarm | event: `ringing`, `snoozed`, `stopped`, `skipped` | `orbion/<node>/event` |
| Snooze, Stop alarm, Skip next alarm | buttons | `orbion/<node>/cmd/snooze`, `.../stop_alarm`, `.../skip_next_alarm` |
| Brightness | number, 0-100 % | `orbion/<node>/state` `brightness`; set on `orbion/<node>/cmd/brightness` |
| Face | select (the carousel's faces) | `orbion/<node>/state` `face`; set on `orbion/<node>/cmd/face` |
| Wi-Fi signal, IP address | diagnostic sensors | `orbion/<node>/state`, `rssi`, `ip` |

- Discovery is one retained message on `homeassistant/device/<node>/config`, sent on each connection and
  again when Home Assistant restarts (its `online` on `homeassistant/status`).
- Availability: `orbion/<node>/availability`, retained `online`, and `offline` as the last will.
- The state is retained and sent when it changes and at least every minute. Events are not retained.
- Commands run as the clock's own controls do. Snooze works only while an alarm rings; Stop while it rings
  or is snoozed; Skip next alarm is the banner's cancel (a snoozed alarm is stopped), without its undo.
- Brightness is the quick sheet's slider: in night mode it sets tonight's night brightness (until the
  night ends, as the slider does), otherwise the day brightness. A sunrise and a ringing alarm still set
  the screen as they always do; the number shows the slider's level, not the screen's at that moment.
- The face set from Home Assistant is the day face; at night the night face still shows.

## Operational Docs

- OTA release procedure: [ota_releases.md](ota_releases.md)
- Railway/status backend: [railway_status.md](railway_status.md)
- Backend service README: [../backend/clock-status/README.md](../backend/clock-status/README.md)
