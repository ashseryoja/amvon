# Amvon

Native Mac app for running slides, lyrics and media live. Same capabilities and workflow as ProPresenter, reads and writes its `.pro` files. `SPEC.md` (Russian) is the full specification: read the sections for your area before starting.

## Hard rules
- **Ours, not theirs.** Reproduce capabilities and behaviour. Name, icons (SF Symbols only), layout, colours, wording, themes and media are original. Never copy ProPresenter's artwork, texts, bundled themes or files into the repo, and do not imitate its look.
- **`.pro` files are lossless.** Change them only through `PresentationDocument.edit`; never drop unknown fields. ProPresenter must be able to open everything we write.
- **The user's ProPresenter data is read-only**: `~/Library/Application Support/RenewedVision/`. Work on copies in a temporary folder. Never put the user's songs, lyrics, media or personal data in the repo, tests, commits or reports.
- No stubs presented as features. Anything that cannot work here (missing SDK, account, hardware) is left out of the interface or clearly says why, and is listed in your final report.
- No network calls the user did not start. No accounts, telemetry or keys.

## Building
- `scripts/sw build`, `scripts/sw test --filter <Module>Tests`, `scripts/sw run Amvon`. Always use this script: it picks the SDK and limits parallel builds across worktrees. Full log: `.build/last.log`.
- Full Xcode is not installed: no xcodebuild, no Metal shader compiler (use Core Image / Core Animation), no XCTest (use Swift Testing).
- Look at your interface without touching the user's screen:
  `AMVON_WORKSPACE=<temp folder> .build/debug/Amvon --mode show --window <id> --snapshot out.png`, then read the PNG. Never use the real workspace while developing. Video layers do not appear in snapshots.

## Architecture
- `ProFormat` file format · `Core` models, `Workspace` stores, `PresentationDocument`, `LiveState`, `CommandCenter`, `UIRegistry` · `Render` drawing, theming, `OutputView` · `Amvon` app shell.
- Feature modules never import each other. They talk through `AppContext`: `commands.run(...)`, `live`, `workspace`, `ui`. Each registers its views, menus and command handlers in `activate(_:)`.
- UI slots: `mode` (ids `show`, `edit`, `reflow`), `sidebar`, `bottom`, `preview`, `transport`, `tool`, `settings`, `window`, `toolbar`.
- `Core.Transition` clashes with SwiftUI's: write it qualified in files importing SwiftUI.

| Module | Owns |
|---|---|
| ShowUI | mode `show`, sidebar: libraries, playlists, slide grid/list, groups, arrangements, search, hot keys, slide context menu, auto-advance, general settings, preview slot |
| EditorUI | modes `edit` and `reflow`, theme editor, quick text style, applying themes to files |
| Screens (+ `Render`) | output windows, screen setup, Looks, masks, stage layouts, live-linked text, transitions, builds, scrolling text |
| MediaAudio | media and audio bins, playback, transport, video inputs, media effects, recording; `MediaSurfaceProvider` |
| LiveTools | timers, messages, props, macros, clear groups, stage message |
| Automation | HTTP/WebSocket API, web remote, MIDI, OSC, calendar, timeline, timecode |
| Interchange | import/export, ProPresenter library import, Bible, media relink, backups |

- Stay inside your module, its tests, and what the table gives you. If you need something in `ProFormat`, `Core`, `Render` or the shell, first try an extension in your own module; otherwise make the smallest additive change and name it in your report. Never rename or change existing signatures there.

## Interface
Dark, calm, dense enough for live use: `Palette` colours in the shell, teal accent, red only for what is on air. Every action reachable by keyboard or menu, tooltips and accessibility labels on icon buttons, empty states that say what to do next. English wording, sentence case.
