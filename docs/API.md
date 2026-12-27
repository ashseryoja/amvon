# Amvon network API

Version 1. HTTP and WebSocket on one port, JSON in both directions, UTF-8. It is off until someone turns it on in Settings, Network. The default port is 8420.

All addresses below start with `http://<mac>:<port>`. The connection is not encrypted: use it on a network you trust.

## Signing in

| | |
|---|---|
| `GET /api/v1/hello` | No sign-in needed. `{"app": "Amvon", "api": 1, "role": null}`; `role` is `"control"` or `"view"` once you are signed in |
| `POST /api/v1/login` | `{"password": "ABCD-2345", "name": "Lobby tablet"}` → `{"role": "control", "token": "…"}`. Also sets a cookie for browsers |
| `POST /api/v1/logout` | Forgets this device |

The password is the code or password from Settings, Network. Keep the token and send it with every request:

```
Authorization: Bearer <token>
```

A token works until the device has been away for 30 days or someone forgets it in Settings. Two roles exist: `control` may do everything, `view` may only read.

After five wrong attempts from one address the answer is `429` with `Retry-After`, starting at 30 seconds and doubling up to 15 minutes.

## Rules for every request

- `Host` must be an IP address, `localhost` or this Mac's `.local` name, with the right port. Otherwise `421`.
- When `Origin` is sent it must be the page's own address. Other web pages get `403`. A request signed in by cookie must send it.
- `POST` needs `Content-Type: application/json`, otherwise `415`, and a `Content-Length`; chunked bodies are not accepted.
- Limits: address 2 KB, headers 16 KB, body and WebSocket message 64 KB, 24 connections from one address.
- Files are never named by path. Presentations and libraries have identifiers, and only presentations inside a library can be opened.

Errors look like `{"error": "There is no such slide"}` with a fitting status: `400` bad request, `401` sign in first, `403` not allowed, `404` no such thing, `409` cannot be done now, `503` failed.

## Reading

| `GET` | Answer |
|---|---|
| `/api/v1/status` | `role`, `live`, `clock` (both described below) and `revision` |
| `/api/v1/libraries` | `libraries`: `id`, `name`, `count` |
| `/api/v1/libraries/{id}?search=text` | `presentations`: `id`, `name` |
| `/api/v1/playlists` | `playlists`: `id`, `name`, `folder`, `items` |
| `/api/v1/playlists/{id}` | One playlist. An item has `id`, `name`, `kind` (`header`, `presentation`, `media`, `placeholder`), and `color` or `presentation`; `presentation` is null when the file is not in a library |
| `/api/v1/presentations/{id}` | `name`, `width`, `height`, `announcement` (true when its slides play on the announcements layer) and `slides` in running order: `slide` (identifier), `position` from 0, `label`, `group`, `color`, `text`, `enabled`, `media`, `version` |
| `/api/v1/presentations/{id}/slides/{slide}/thumbnail?width=320` | JPEG, 80 to 1280 pixels wide, with `ETag` |
| `/api/v1/controls` | Names and identifiers of `timers`, `props`, `macros`, `looks`, `stageLayouts`, `media` |

A slide that appears twice in an arrangement has the same `slide` and different `position`.

## Doing

`POST /api/v1/command` with one of these objects. The answer is `{"ok": true}` or an error.

| Object | |
|---|---|
| `{"action": "next"}`, `{"action": "previous"}` | Change the slide |
| `{"action": "trigger", "presentation": id, "slide": id, "position": 3}` | Show a slide. `slide` or `position` is enough; with neither, the first slide |
| `{"action": "slideNumber", "number": 5}` | Slide 5 of the presentation on air, counted from 1 |
| `{"action": "clear", "layer": "slide"}` | Layers: `timers`, `props`, `announcements`, `slide`, `media`, `videoInput`, `audio` |
| `{"action": "clearAll"}` | |
| `{"action": "look", …}`, `{"action": "macro", …}` | |
| `{"action": "timer", …, "do": "start"}` | `start`, `stop`, `reset`, `show` on the screen, `hide` |
| `{"action": "prop", …, "on": true}` | Without `on` it switches over |
| `{"action": "stageLayout", …, "screen": "Stage"}` | Without `screen` the first stage screen |
| `{"action": "media", …}`, `{"action": "audio", …}` | Play an item from the bins |
| `{"action": "playlist", …, "press": true}` | Start a playlist of the DJ panel. With `press` it does what its shortcut does: pressed again it ends |
| `{"action": "transport", "layer": "audio", "do": "seek", "seconds": 30}` | Layers `media` and `audio`. `play`, `pause`, `toggle`, `seek`, `skip`; the last two need `seconds` |
| `{"action": "timeline", "presentation": id, "play": true}` | Play or pause |
| `{"action": "record", "on": true}` | Start or stop recording |

Where the table shows `…`, name the thing with `"id"` or with `"name"` (any letter case).

```sh
curl -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" -d '{"action": "next"}' http://127.0.0.1:8420/api/v1/command
```

## Live updates

Open a WebSocket at `/api/v1/live` with the same sign-in. The server sends the whole state of a topic at once and again whenever it changes, at most ten times a second. A slow client gets fewer updates, never old ones.

- `{"topic": "live", "data": {…}}`: `slide` and `announcement` (null or `presentation`, `name`, `slide`, `position`, `total`, `group`, `text`, `nextText`, `notes`), `media`, `audio`, `layers`, `look`, `timer` (the one on the screen, or null), `props`, `audienceOn`, `stageOn`, `recording`, `current` (the presentation open on the Mac).
- `{"topic": "clock", "data": {…}}`: `timers` (identifier → text), `timerColors`, `videoRemaining`, `audioRemaining`, `timecode`, and `media` and `audio` with `position`, `duration`, `playing`.
- `{"topic": "lists", "data": {"revision": 4}}`: a new number means that libraries, playlists or controls changed and are worth reading again.

Send the same objects as for `/api/v1/command`. Add `"request"` with a number or text to recognise the answer: `{"topic": "reply", "request": 1, "ok": true}`, or `"ok": false` with `status` and `error`.

The server closes the socket with `4401` when the device is forgotten, `1009` when a message is too large and `1008` when more than 50 are waiting.

## OSC

Off by default, UDP port 8421, one chosen network and a list of addresses that may send. There is no password in this protocol.

| Address | Arguments |
|---|---|
| `/amvon/next`, `/amvon/previous` | |
| `/amvon/slide` | Number from 1 |
| `/amvon/clear`, `/amvon/clear/{layer}` | |
| `/amvon/macro`, `/amvon/look`, `/amvon/media`, `/amvon/audio` | Name, or `/amvon/macro/{name}` |
| `/amvon/timer/start`, `/stop`, `/reset`, `/show`, `/hide` | Name |
| `/amvon/prop` | Name, then 1 to show or 0 to hide |
| `/amvon/playlist` | Name of a DJ playlist, or `/amvon/playlist/{name}`; the same as its shortcut |
| `/amvon/transport/{media or audio}/{play, pause, toggle, seek, skip}` | Seconds for the last two |
| `/amvon/record` | 1 or 0 |

Buttons that send 1 when pressed and 0 when released act on the press. Spaces in an address are written `%20`.
