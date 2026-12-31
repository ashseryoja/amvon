# Amvon

> **Working on the Windows version (folder `windows/`)?** Follow `windows/CLAUDE.md`. Of this file only the hard rules, the rules on several sessions and the interface section apply there.

Native Mac app for running slides, lyrics and media live. Same capabilities and workflow as ProPresenter, reads and writes its `.pro` files. `SPEC.md` (Russian) is the full specification: read the sections for your area before starting.

## Hard rules
- **Ours, not theirs.** Reproduce capabilities and behaviour. Name, icons (SF Symbols only), layout, colours, wording, themes and media are original. Never copy ProPresenter's artwork, texts, bundled themes or files into the repo, and do not imitate its look.
- **`.pro` files are lossless.** Change them only through `PresentationDocument.edit`; never drop unknown fields. ProPresenter must be able to open everything we write.
- **The user's ProPresenter data is read-only**: `~/Library/Application Support/RenewedVision/`. Work on copies in a temporary folder. Never put the user's songs, lyrics, media or personal data in the repo, tests, commits or reports.
- No stubs presented as features. Anything that cannot work here (missing SDK, account, hardware) is left out of the interface or clearly says why, and is listed in your final report.
- No network calls the user did not start. No accounts, telemetry or keys.

## Building
- Working on one module, always set `AMVON_ONLY`: `AMVON_ONLY=ShowUI scripts/sw build`, `AMVON_ONLY=ShowUI scripts/sw test --filter ShowUITests`. It builds the app with your module alone in `.build-only/ShowUI`, so other sessions' unfinished work cannot break yours. The app is then `.build-only/ShowUI/debug/Amvon`, the full log `.build-only/ShowUI/last.log`.
- Without `AMVON_ONLY` the script builds everything in `.build`: only the coordinating session does this.
- `scripts/package` builds the finished `dist/Amvon.app`. `scripts/check-format <files>` checks `.pro` files against the format description inside the installed ProPresenter. Start timing tests (`ScreensTests`, suite `Speed`) alone: other suites beside them slow them down. The same goes for `MediaAudioTests` and `SignalTests` (real NDI, kept on this Mac by `Receiver.swift`, skipped without NDI Tools); two copies of `BrowserOnAir` at once even make macOS ask about recording the screen.
- Always use this script: it picks the SDK and lets two builds run at a time on this Mac.
- Full Xcode is not installed: no xcodebuild, no Metal shader compiler (use Core Image / Core Animation), no XCTest (use Swift Testing).
- Look at your interface without touching the user's screen:
  `AMVON_WORKSPACE=<temp folder> .build-only/<Module>/debug/Amvon --mode show --window <id> --snapshot out.png`, then read the PNG. Shorter: `AMVON_ONLY=<Module> scripts/snap <temp folder> <name> --mode show`. Never use the real workspace while developing. Video layers do not appear in snapshots.

## Architecture
- `ProFormat` file format · `Core` models, `Workspace` stores, `PresentationDocument`, `LiveState`, `CommandCenter`, `UIRegistry` · `Render` drawing, theming, `OutputView` · `Amvon` app shell.
- Feature modules never import each other. They talk through `AppContext`: `commands.run(...)`, `live`, `workspace`, `ui`. Each registers its views, menus and command handlers in `activate(_:)`.
- A presentation says itself which layer its slides go to (`ProPresentation.isAnnouncement`). `commands.show` follows it, so pass `asAnnouncement` only to decide otherwise for once. Announcements have media of their own, `live.announcementMedia`.
- UI slots: `mode` (ids `show`, `edit`, `bible`, and `browser`, which has a button in `center` instead of a place among the modes), `sidebar`, `bottom`, `preview`, `transport`, `tool`, `settings`, `window`, `toolbar`, `center`, `menuBar` (the small window under the icon in the menu bar of the Mac, 344 wide; `Sources/Amvon/MenuBar.swift`).
- Shared by every module, so do not write another: `workspace.list(name)` for a list of settings (read carefully, saved on quit, in backups), `ui.notices.post` for a message to the operator, `store.edit(name, context.undo.lists)` for a change ⌘Z takes back, `MediaItem.choose`, `MediaItem.Kind.of`, `context.take` for files that are added, `context.willSave` for what is still being typed, the fields of `Render/Controls`, `BoxCanvas` for anything dragged on a picture.
- `Core.Transition` clashes with SwiftUI's: write it qualified in files importing SwiftUI.

| Module | Owns |
|---|---|
| ShowUI | mode `show`, sidebar: libraries, playlists, slide grid/list, groups, arrangements, search, hot keys, slide context menu, auto-advance, general settings, preview slot |
| EditorUI | mode `edit`, theme editor, quick text style, applying themes to files |
| Screens (+ `Render`, `NDIBridge`) | output windows, NDI signals (`SPEC.md` 7), screen setup, Looks, masks, stage layouts, live-linked text, transitions, builds, scrolling text |
| MediaAudio | media and audio bins, DJ panel (playlists with rules, return to the music before, shortcuts, QLab import; `SPEC.md` 11а), playback, transport, video inputs, media effects, recording, the web browser (`Browser/`; `SPEC.md` 11а); `MediaSurfaceProvider` |
| LiveTools | timers (counting, showing on the screen, their look), props, macros. No messages, stage message or clear group panel: `SPEC.md` 11а |
| Automation | HTTP/WebSocket API, web remote, MIDI, OSC, calendar, timeline, timecode |
| Interchange | import/export, ProPresenter library import, mode `bible` (`SPEC.md` 11а), media relink, backups |

- Stay inside your module, its tests, and what the table gives you. If you need something in `ProFormat`, `Core`, `Render` or the shell, first try an extension in your own module; otherwise make the smallest additive change and name it in your report. Never rename or change existing signatures there.

## Keeping the main window smooth
- `LiveState` changes on every slide, timer and second of video. A view that needs one value of it watches a `Part` (`Core/Part.swift`), not the whole object. Anything that changes several times a second goes into its own small observable, watched only by the view that shows it.
- No `ViewThatFits` in the main window: it measures every variant on every change. Choose by width.
- Measure: `AMVON_SILENT=1 AMVON_WORKSPACE=<copy> .build/release/Amvon --mode show --open <song> --bench` (release build). Scrolling must not hold the main thread longer than 16 ms, with a video or without.

## Several sessions share this folder
- Edit only files your area owns. Before touching a shared file (`ProFormat`, `Core`, `Render`, `Amvon`, `Package.swift`, `CLAUDE.md`, `SPEC.md`) read it again right then: someone may have changed it. Make one small additive edit with the Edit tool, build at once, and commit it separately.
- If a shared file breaks because of someone else's edit in progress, wait a minute and build again before fixing it yourself.
- Commit often, naming your own paths: `git add <paths> && git commit -m "…" -- <paths>`. Never `git add -A`, `stash`, `checkout`, `reset`, `restore`, `clean`, `rebase`, `push` or switch branches: these would touch other sessions' work. If the index is locked, retry.
- Put temporary files outside the repo.

## Interface
`docs/DESIGN.md` is binding for every view: black, minimal, glassy, white accent, red only for what is on air. Use the `DS` names and pieces from `Sources/Render/Design.swift`. Every action reachable by keyboard or menu, tooltips and accessibility labels on icon buttons, empty states that say what to do next. English wording, sentence case.
