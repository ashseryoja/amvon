# Amvon: таймеры, сообщения, макросы

## Background
Amvon is the user's own native Mac app (Swift, SwiftUI/AppKit) with the capabilities of ProPresenter, reading and writing its `.pro` files. The foundation is on `main`; seven sessions each build one module at the same time in this one shared folder, and a coordinating session puts everything together. `CLAUDE.md` holds the binding rules, build commands and architecture; `SPEC.md` (Russian) is the full specification. The user speaks Russian: write to them in Russian. Name, look, icons and wording are our own; only capabilities and behaviour are reproduced. You may look at how things work in ProPresenter (bundle `com.renewedvision.propresenter`, installed here) with the background computer-use tools `app_*`: request access yourself, work in the background only, hold the app briefly and call `app_release` right after, because other sessions need it too. It is the user's real production program: observe only. Never switch Audience or Stage on, never trigger slides or media, never edit, create, move or delete their content or settings. If access is refused or busy, carry on from `SPEC.md`.

## Task
Build the `LiveTools` module in `Sources/LiveTools` with tests in `Tests/LiveToolsTests`. Read `CLAUDE.md`, then `SPEC.md` sections 2, 3, 6 and 10, then `Sources/Core` and `Sources/Render/OutputView.swift`.

Deliver, fully working, each as a `tool` slot view:
- Timers: countdown, countdown to a time of day, elapsed; overrun, colour changes near the end, start/stop/reset for one and all, several running at once, formats. The engine must not drift (compute from dates, not by counting ticks), must handle midnight and sleep/wake, publishes `live.timerText` only when the text changes, and handles `Command.timer`.
- Messages: editor with text and tokens (free text, timer, clock), theme slide choice, show/hide, fill in token values before showing, auto-clear after a time, several at once.
- Props: list with thumbnails and collections, create from text, shape, image or by copying a slide from the current presentation, edit basic text and position here (the full canvas belongs to the Editor session), several at once, auto-clear, transition.
- Macros: collections, colour and symbol, editor that adds, edits, reorders and removes every `Command` kind with proper pickers (looks, stage layouts, timers, messages, props, media, audio, clear layers, slides, MIDI, stage message), run by click and by a user-chosen global-in-app shortcut, protection against macros that call each other endlessly. Songs refer to macros by identifier or name, and most of this user's slides use one, so matching must work and a missing macro must be reported once, not silently ignored.
- Clear groups: which layers, symbol, stop timelines; shown as buttons and in the Actions menu with shortcuts.
- Stage message: type, show, clear, recent messages, flash.
- Settings page for defaults of these tools.

Done means: `AMVON_ONLY=LiveTools scripts/sw build` and `AMVON_ONLY=LiveTools scripts/sw test` pass, tests cover timer arithmetic with an injected clock (midnight, overrun, pause and resume), tokens, auto-clear, macro order, recursion and saving and loading, you looked at snapshots of every view with neutral content and fixed what looked wrong, and your files are committed on `main` the way `CLAUDE.md` describes for a shared folder. Finish with a short report: what works, what does not, any changes outside your module.
