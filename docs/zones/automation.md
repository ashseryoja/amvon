# Amvon: управление по сети, MIDI, таймлайн

## Background
Amvon is the user's own native Mac app (Swift, SwiftUI/AppKit) with the capabilities of ProPresenter, reading and writing its `.pro` files. The foundation is on `main`; seven sessions each build one module at the same time in this one shared folder, and a coordinating session puts everything together. `CLAUDE.md` holds the binding rules, build commands and architecture; `SPEC.md` (Russian) is the full specification. The user speaks Russian: write to them in Russian. Name, look, icons and wording are our own; only capabilities and behaviour are reproduced. You may look at how things work in ProPresenter (bundle `com.renewedvision.propresenter`, installed here) with the background computer-use tools `app_*`: request access yourself, work in the background only, hold the app briefly and call `app_release` right after, because other sessions need it too. It is the user's real production program: observe only. Never switch Audience or Stage on, never trigger slides or media, never edit, create, move or delete their content or settings. If access is refused or busy, carry on from `SPEC.md`.

## Task
Build the `Automation` module in `Sources/Automation` with tests in `Tests/AutomationTests`. Read `CLAUDE.md`, then `SPEC.md` sections 6, 8, 9 and 10, then `Sources/Core`.

Deliver, fully working:
- Network control, off by default: an HTTP and WebSocket server on `Network.framework` with our own documented JSON API: status, libraries, playlists, presentations, slides with thumbnails, trigger, next/previous, clear, looks, macros, timers, messages, props, stage messages, media transport, and live updates over WebSocket. Require a password whenever it is on (random pairing code by default, stored in the Keychain or as a salted hash, constant-time comparison, limited attempts), a view-only role and a control role, checks on `Origin` and `Host` to stop hostile web pages, size limits, and no file access outside the libraries.
- Web remote served from that server, usable on a phone: slides with thumbnails, next and previous, clear buttons, timers, messages, macros; and a stage view page. Self-contained, no external resources. Show the address and a QR code in settings.
- MIDI through CoreMIDI: input mapping to any `Command` with learn mode, note, control change and program change; output for `Command.midi`; device list that follows plugging and unplugging.
- OSC over UDP: same commands, off by default, bound to a chosen interface with an allow-list.
- Calendar window: scheduled commands once or repeating by weekday, enable and disable, next runs, correct across daylight-saving changes and sleep; late events within a chosen limit run once, never in a burst.
- Timeline window for a presentation: record cues with `CommandCenter.performed` while audio plays, edit, move and delete cues, play, pause, seek, loop; handles `Command.timeline`. Keep timelines in the workspace, keyed by presentation, so `.pro` files stay untouched.
- Timecode: read LTC from an audio file or a chosen input and MIDI timecode, publish `live.timecode`, follow a timeline. Ask for the microphone only when the user turns this on.
- Settings pages. Command names shown to the user must read as plain text everywhere.

During development bind only to 127.0.0.1 and close servers after tests. Services that need accounts or keys (Planning Center, CCLI SongSelect, streaming platforms) are not part of this: do not show them.

Done means: `AMVON_ONLY=Automation scripts/sw build` and `AMVON_ONLY=Automation scripts/sw test` pass, tests cover authentication, roles, rejected origins, malformed and oversized requests, WebSocket updates, MIDI and OSC parsing, schedule arithmetic, timeline playback and an LTC signal you generate yourself, you looked at the web remote in the built-in browser at phone size and at snapshots of every window and fixed what looked wrong, the API is described in `docs/API.md`, and your files are committed on `main` the way `CLAUDE.md` describes for a shared folder. Finish with a short report: what works, what does not, any changes outside your module.
