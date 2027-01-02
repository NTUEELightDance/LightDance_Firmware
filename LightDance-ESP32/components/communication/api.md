# LightDance ESP32 HTTP API

HTTP API exposed by each LightDance ESP32 device through ESP-IDF's `esp_http_server`.

This document describes the **current firmware implementation** in [`http_handler.c`](http_handler.c), [`scheduler.c`](scheduler.c) and [`app.c`](../app/app.c), including endpoints that are not yet implemented.

## Base URL

```text
http://<device-ip>[:<port>]
```

The port is determined by the firmware's HTTP server configuration. The examples below assume port `80` and device IP `192.168.1.101`.

Endpoints with JSON request bodies use `Content-Type: application/json`. All responses, including errors, are JSON.

## Endpoints

| Method | Endpoint | Description | Implementation |
| --- | --- | --- | --- |
| `GET` | `/api/status` | Read signal, battery, pending and last play, upload progress, reset reason and firmware version | Implemented |
| `GET` | `/api/time` | Read the device's current Wi-Fi TSF time | Implemented |
| `POST` | `/api/play` | Schedule a playback command at a TSF timestamp | Implemented |
| `POST` | `/api/pause` | Pause playback | Not implemented (`501`) |
| `POST` | `/api/stop` | Cancel a scheduled play and stop | Implemented |
| `POST` | `/api/cancel` | Cancel a scheduled play and its delay light without stopping what is playing | Implemented |
| `POST` | `/api/test` | Request a solid-color or rainbow LED test | Solid implemented; rainbow returns `501` until the app has it |
| `POST` | `/api/reset` | Reset the device/application | Not implemented (`501`) |
| `POST` | `/api/upload` | Download and check a pattern file from a URL | Download and checks implemented; the file is not stored yet |
| `POST` | `/api/update` | Request an OTA firmware update using a URL | Returns `501` until the app has OTA |

## Response conventions

Most POST endpoints return HTTP `200 OK` with:

```json
{"ok": true}
```

Every error, on every endpoint, returns a non-200 status with:

```json
{"ok": false, "error": "TSF_PAST", "msg": "play_at is past or within 20 ms"}
```

`error` is a fixed code for programs to compare; `msg` is human-readable and may change.

| Status | `error` | When |
| --- | --- | --- |
| `400` | `BAD_JSON` | Body is empty, 256 bytes or longer, or not valid JSON |
| `400` | `MISSING_FIELD` | A required field is missing or has the wrong type |
| `400` | `BAD_VALUE` | A field is out of range or not an allowed value |
| `400` | `TSF_PAST` | `play_at` is in the past or less than 20 ms away |
| `409` | `BAD_STATE` | Not possible right now, e.g. a play or another upload while an upload is running |
| `500` | `SCHEDULE_FAIL` | The scheduler failed for another reason |
| `500` | `NO_MEMORY` | The device could not start the work |
| `501` | `NOT_IMPLEMENTED` | The endpoint or option exists but this firmware does not support it yet |
| `503` | `TSF_NOT_READY` | No Wi-Fi beacon received yet, so there is no TSF time |

**Important:** `{"ok": true}` means the request was accepted. For `play` it also means the playback timer is armed. It does **not** guarantee that an application command was executed or that an OTA update succeeded. Application command senders do not check whether `xQueueSend()` succeeds.

`GET /api/status` and `GET /api/time` return different response schemas, documented below.

## API reference

### `GET /api/status`

Return the device's signal, battery, scheduled and last playback, why it last restarted, and its firmware version.

**Request**

```bash
curl http://192.168.1.101/api/status
```

**Response — `200 OK`**

```json
{
  "rssi": -55,
  "battery_mV": null,
  "mac": "a8:42:e3:4c:6f:58",
  "pending": [{"cmd": "play", "target_tsf": 123556789, "remaining_us": 99667, "from_ms": 0}],
  "last_fire": {"cmd": "play", "target_tsf": 120000000, "fired_tsf": 120000012, "from_ms": 0},
  "job": {"type": "upload", "state": "running", "progress": 42, "error": null},
  "reset_reason": "POWERON",
  "fw": "a419658-dirty"
}
```

| Field | Type | Description |
| --- | --- | --- |
| `rssi` | integer | Signal strength of the router in dBm, e.g. `-55`; `0` if unknown |
| `battery_mV` | integer (`uint32`) or `null` | Measured battery voltage in millivolts; this is not a battery percentage. Always `null` until the app reports it |
| `mac` | string | Station MAC address, a stable ID for the board even if its IP changes |
| `pending` | array | Scheduled commands; `[]` if none. At most one entry for now, since only one play can be pending |
| `pending[].cmd` | string | Always `"play"` for now |
| `pending[].target_tsf` | integer | The `play_at` it will fire at |
| `pending[].remaining_us` | integer | Microseconds until it fires, from the local clock, so it stays valid while Wi-Fi is down |
| `pending[].from_ms` | integer | Position in the pattern it will start from |
| `last_fire` | object or `null` | The last play that fired since boot; `null` if none yet |
| `last_fire.cmd` | string | Always `"play"` for now |
| `last_fire.target_tsf` | integer | The `play_at` that was requested |
| `last_fire.fired_tsf` | integer | The TSF read just before playback started; `fired_tsf - target_tsf` is the scheduling error |
| `last_fire.from_ms` | integer | Position in the pattern it started from |
| `job` | object or `null` | The latest upload since boot; `null` if none |
| `job.type` | string | Always `"upload"` for now |
| `job.state` | string | `running`, `done` or `failed` |
| `job.progress` | integer | Percent of the file received and checked, 0–100 |
| `job.error` | object or `null` | When `failed`: `{"error": <code>, "msg": <reason>}`, with codes listed under `POST /api/upload` |
| `reset_reason` | string | Why the device last restarted: `POWERON`, `SW` (restart or OTA), `PANIC`, `INT_WDT`, `TASK_WDT`, `WDT`, `BROWNOUT`, `DEEPSLEEP`, `EXT`, or `UNKNOWN` |
| `fw` | string | Firmware version from the app description (the build's `git describe` unless the project sets a version) |

`state` and `frame_ms` from the design draft are not included yet: they need playback state from the application.

### `GET /api/time`

Return the current Wi-Fi Timing Synchronization Function (TSF) timestamp from the device's station interface (`WIFI_IF_STA`).

**Request**

```bash
curl http://192.168.1.101/api/time
```

**Response — `200 OK`**

```json
{
  "tsf_us": 123456789
}
```

| Field | Type | Description |
| --- | --- | --- |
| `tsf_us` | integer (`int64`) | Current device Wi-Fi TSF timestamp, in microseconds |

The value is **not** a Unix timestamp. Its validity depends on the station's Wi-Fi/TSF state.

**Error response — `503 Service Unavailable`**

When the TSF value is `0` (no beacon received yet), the handler returns `TSF_NOT_READY`.

### `POST /api/play`

Schedule a playback command using an absolute target TSF timestamp.

**Request body**

```json
{
  "play_at": 123556789,
  "from_ms": 0,
  "prep_ms": 2000
}
```

| Field | Type | Required | Description |
| --- | --- | --- | --- |
| `play_at` | JSON number | Yes | Target TSF timestamp in microseconds, in the same time base as `tsf_us` from `GET /api/time`. Must be at least 20 ms in the future; there is no upper limit. |
| `from_ms` | JSON number | No, default `0` | Position in the pattern to start from, in ms (seek). Use it to resume after a pause: every device starts from the same position at the same `play_at`. Currently only `0` is accepted, because the application cannot start mid-pattern yet; other values return `501`. |
| `prep_ms` | JSON number | No, default `0` | How long to show the delay light from now, in ms, 0 to 2^32-1. `0` means no delay light. The light always goes off 100 ms before `play_at`, so a longer value is cut short. |

**Example**

```bash
curl -X POST http://192.168.1.101/api/play \
  -H "Content-Type: application/json" \
  -d '{"play_at":123556789}'
```

**Responses**

- `200 OK` — `{"ok":true}`: the play is scheduled
- `400 Bad Request` — `BAD_JSON`, `MISSING_FIELD` (`play_at` is not a number), `BAD_VALUE` (`play_at` negative or above 2^53, or `from_ms` / `prep_ms` not a number from 0 to 2^32-1), or `TSF_PAST`
- `409 Conflict` — `BAD_STATE` if an upload is running
- `501 Not Implemented` — `NOT_IMPLEMENTED` if `from_ms` is not 0
- `500 Internal Server Error` — `SCHEDULE_FAIL`
- `503 Service Unavailable` — `TSF_NOT_READY`

**Behavior and limitations**

- The firmware converts `play_at` to the board's local timer and calls `app_send_play()` when the device's TSF reaches it. In testing, two boards fired within about 50 µs of each other.
- While waiting, the firmware reads the TSF again every 10 s and once more about 500 ms before the target, to correct for clock drift. Long delays are as accurate as short ones.
- The router is assumed **never to restart** during a show. If it did, its TSF would start over and a pending play would move with it (far into the future), so send `stop` and a new `play` after a router restart.
- Only one play can be pending. A new `play_at` **replaces** the pending one.
- Sending the **same** `play_at` and `from_ms` again does nothing and returns `200 OK`, so resending after a timeout is safe and will not play twice. The same `play_at` with a different `from_ms` replaces the pending play.
- Once scheduled, the play fires on time even if Wi-Fi drops before the target.
- Under heavy Wi-Fi interference a request can take more than 1 s to arrive. Leave enough margin (a few seconds) between sending and `play_at`, check each reply, and resend until every device returns `200 OK`.
- What the application does on play depends on the app; it does not play uploaded pattern data yet.

**Delay light (`prep_ms`)**

Like the preparation light in the legacy firmware, so performers can see that a play is coming:

- When the play is accepted, the firmware calls `app_send_test_solid(255, 0, 0)` (solid red).
- After `prep_ms`, or 100 ms before `play_at` if that is sooner, it calls `app_send_stop()` to turn the light off. If the light is somehow still on when the play fires, the stop is sent just before the play.
- Resending the same play does not light it again. A new play with a different `play_at` restarts it; a new play with `prep_ms` 0 turns it off.
- `cancel` and `stop` turn it off.
- Known issue in the current application: `app_send_test_solid()` queues a play event instead of a test event, so the red light does not show until the application fixes it.

For client-side scheduling, retrieve `/api/time` first and calculate a future timestamp. All devices on the same router share this TSF time base, so the time can be read from any one of them.

### `POST /api/pause`

Reserved for pausing playback.

**Request**

```bash
curl -X POST http://192.168.1.101/api/pause
```

**Response — `501 Not Implemented`**

```json
{"ok": false, "error": "NOT_IMPLEMENTED", "msg": "not supported by this firmware yet"}
```

**Status:** Not implemented. Waiting for an application pause function.

### `POST /api/stop`

Cancel any scheduled play and its delay light, then send a stop command to the application via `app_send_stop()`.

The scheduled play is cancelled **before** the stop is sent, so a play cannot start after a stop.

**Request**

```bash
curl -X POST http://192.168.1.101/api/stop
```

**Response — `200 OK`**

```json
{"ok": true}
```

### `POST /api/cancel`

Cancel the scheduled play, if any, and turn off its delay light. What is playing now keeps playing. This matches `LPS_CMD_CANCEL` in the legacy firmware. Use `stop` to also stop playback.

**Request**

```bash
curl -X POST http://192.168.1.101/api/cancel
```

**Response — `200 OK`**

```json
{"ok": true}
```

The response is the same whether or not a play was scheduled; check `pending` in `GET /api/status` to see what is left.

### `POST /api/test`

Request an LED test pattern. `mode` must be `solid` or `rainbow`; only `solid` currently produces a defined color.

#### Solid-color test

**Request body**

```json
{
  "mode": "solid",
  "color": {
    "r": 255,
    "g": 0,
    "b": 0
  }
}
```

| Field | Type | Required | Description |
| --- | --- | --- | --- |
| `mode` | string | Yes | Must be `"solid"` for this operation |
| `color` | object | Yes | RGB color object |
| `color.r` | JSON number | Yes | Red component, `0`–`255` |
| `color.g` | JSON number | Yes | Green component, `0`–`255` |
| `color.b` | JSON number | Yes | Blue component, `0`–`255` |

Values outside `0`–`255` are rejected with `BAD_VALUE`. Fractional values are truncated.

When the command is processed, the same color is applied to all eight LED strips (100 LEDs each).

**Example**

```bash
curl -X POST http://192.168.1.101/api/test \
  -H "Content-Type: application/json" \
  -d '{"mode":"solid","color":{"r":255,"g":0,"b":0}}'
```

#### Rainbow test

**Status:** Not implemented. The app has no rainbow test yet, so the request is checked and answered with `501`.

**Request body**

```json
{
  "mode": "rainbow"
}
```

**Responses**

- `501 Not Implemented` — `NOT_IMPLEMENTED`
- `400 Bad Request` — `BAD_JSON`, `MISSING_FIELD` (`mode` is not a string), or `BAD_VALUE` (unknown `mode`, or `r`/`g`/`b` missing or outside `0`–`255`)

### `POST /api/reset`

Reserved for device/application reset.

**Request**

```bash
curl -X POST http://192.168.1.101/api/reset
```

**Response — `501 Not Implemented`**

```json
{"ok": false, "error": "NOT_IMPLEMENTED", "msg": "not supported by this firmware yet"}
```

**Status:** Not implemented. Waiting for an application reset function.

### `POST /api/upload`

Ask the device to download a pattern file (`pattern.dat`, PT_Format v2.0.0) from a URL on the local network. The download runs in the background; follow it with `job` in `GET /api/status`.

Starting an upload first cancels everything pending, like `POST /api/cancel`: the scheduled play and its delay light. A show is not running during an upload, and this keeps a play from starting on a half-written file. Until the upload ends, `POST /api/play` returns `409 BAD_STATE`.

**Request body**

```json
{
  "url": "http://192.168.1.10:8000/pattern.dat"
}
```

| Field | Type | Required | Description |
| --- | --- | --- | --- |
| `url` | string | Yes | `http://` URL of the file, usually a PC on the same network (for example `python -m http.server`). `https://` is not accepted. |

**Example**

```bash
curl -X POST http://192.168.1.101/api/upload \
  -H "Content-Type: application/json" \
  -d '{"url":"http://192.168.1.10:8000/pattern.dat"}'
```

**Responses**

- `200 OK` — `{"ok":true}`: the download started; it has not finished
- `400 Bad Request` — `BAD_JSON`, `MISSING_FIELD` if `url` is not a non-empty string, or `BAD_VALUE` if it does not start with `http://`
- `409 Conflict` — `BAD_STATE` if another upload is running
- `500 Internal Server Error` — `NO_MEMORY` if the download task could not start

**Checks while downloading**

The file is checked as it arrives, following PT_Format v2.0.0: magic `LDPT`, major version 2, reserved bytes, OF flags, at most 300 LEDs per strip, `frame_size = 9 + 3P`, header and frame CRC-32, timestamps starting at 0 and increasing, the last frame with fade 0, and the exact file size `80 + N × S`. If any check fails, `job.state` becomes `failed` with one of:

| `job.error.error` | Meaning |
| --- | --- |
| `HTTP_FAIL` | Could not connect, the server did not answer `200`, or the connection dropped |
| `BAD_FORMAT` | The file breaks the format; `msg` says which rule |
| `SIZE_MISMATCH` | The file is shorter or longer than the header says, or `Content-Length` disagrees with it |
| `TOO_LARGE` | The file does not fit in the `storage` partition |
| `STORAGE_FAIL` | Writing the file failed |
| `NO_MEMORY` | A frame does not fit in memory |

**Status:** The download and checks are implemented. The file is **not stored yet**: the storage component has no write API, so the data is thrown away after it passes the checks. Playback does not use uploaded files yet.

### `POST /api/update`

Request an OTA firmware update.

**Status:** Not implemented. The firmware will pass the URL to the application's `app_http_ota()`, which downloads and flashes the image; like an upload, it will first cancel everything pending. Until the application has `app_http_ota()`, the URL is checked and the request is answered with `501`.

**Request body**

```json
{
  "url": "https://ota.example.com/LightDance-ESP32.bin"
}
```

| Field | Type | Required | Description |
| --- | --- | --- | --- |
| `url` | string | Yes | URL of an ESP32 application firmware image |

**Responses**

- `501 Not Implemented` — `NOT_IMPLEMENTED` if `url` is a non-empty JSON string
- `400 Bad Request` — `BAD_JSON`, or `MISSING_FIELD` if `url` is missing, not a string, or empty

## Serial log

Every request prints a line on the serial monitor (`idf.py monitor`), so a demo or a bug can be followed without a client:

| When | Log |
| --- | --- |
| Any error reply | `W http_handler: <uri> <status>: <error> <msg>` |
| `GET /api/time` | `I http_handler: time: {"tsf_us":...}` |
| `GET /api/status` | `I http_handler: status: {...}` (the whole reply) |
| `POST /api/play` | `I http_handler: play at <tsf> from <ms> ms, prep <ms> ms: <result>` |
| Play fires | `I scheduler: Fired at TSF <tsf>, <n> us after the target` |
| Delay light | `I http_handler: delay light on for <ms> ms`, then `delay light off` |
| `stop`, `cancel`, `pause`, `reset` | `I http_handler: stop` and so on |
| `POST /api/test` | `I http_handler: test solid: r g b` or `test rainbow` |
| `POST /api/upload` | `I http_handler: upload <url>: <result>`, then `I upload: <url> done` or `W upload: <url> failed: <error> (<msg>)` |
| `POST /api/update` | `I http_handler: update: <url>` |

The `Fired` line is printed after the play is handed to the application, so logging never delays it. A client polling `time` or `status` often fills the log; that is the price of seeing every request.

## Current implementation notes

- JSON requests are buffered in a `char buf[256]`. A JSON request body must be **1–255 bytes**; empty or larger bodies are rejected with `400 Bad Request` for the endpoints that call `recv_json()`.
- No authentication or authorization is implemented in the shown HTTP handlers; restrict device network access as appropriate.
- The shown handlers do not explicitly validate the request `Content-Type` header.
- `POST /api/pause`, `/api/reset`, `/api/update` and the rainbow test return `501 Not Implemented` until the components they need are ready.
- The HTTP server disables Nagle's algorithm (`TCP_NODELAY`), so small replies are sent immediately (median round trip about 36 ms in testing).
- Wi-Fi reconnects automatically and never gives up, retrying every 500 ms.
