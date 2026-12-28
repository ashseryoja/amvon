# Amvon for Windows

The same program as the Mac app in `../Sources`, written again in C++20 with Qt 6.12 (Qt Quick) for Windows 10 (1809 and later) and Windows 11. It does everything the Mac app does, in the same places, with the same files. The Mac app and its Swift code are the specification: before writing something, read how it works there, and in `../SPEC.md` (Russian) and `../docs/zones/`.

The same code builds and runs on this Mac, so you can build, test and look at it here. The Mac build is only for development; the product is the Windows one, built and tested by `.github/workflows/windows.yml` on branch `windows`.

## Hard rules (besides those of `../CLAUDE.md`)
- **Do not change anything outside `windows/`**, above all not `../Sources`. Of `../CLAUDE.md` the hard rules, the rules on several sessions and `../docs/DESIGN.md` apply; its building section is for the Mac app.
- **Icons are ours.** SF Symbols may not be used on Windows. `src/Design/symbols/<name>.svg` are drawings of our own under the names the Mac code uses. Need another: draw it in the same family with `scripts/icons`, never copy one.
- **No downloads**: no library, package, font, icon or sound beyond Qt and the C++ library. If something cannot be done without one, say so in your report.
- The user's real data stays untouched: their ProPresenter folder and QLab project are read-only, their Amvon workspace is not to be opened by the Windows version. Work on temporary folders with made-up content. Nothing of theirs in code, tests, commits or reports: no lyrics, Bible text, names of songs, files, playlists.
- Files stay compatible: `.pro` files lossless as in the Mac app, and every settings file of the workspace has exactly the JSON the Mac app writes (`tests/Core/golden` has examples), so a workspace can move between computers. A setting only one system has goes into a file of its own.
- Nothing is pretended: what cannot work is left out or says why, and is in your report.

## Building (on this Mac; tools in `~/.amvon-tools`)
- **Do not overload this Mac.** It is the user's own computer (16 GB), it crashed before when too much heavy work ran at once, and they use it meanwhile. One heavy thing at a time per session: a build, a test run, a measurement or a video, never two in parallel, never in the background beside another. Always `scripts/w`, which lets two builds run in all, with low priority, and waits when memory is short; no `cmake`, `ninja`, `clang` or full Swift builds beside it. No test that takes more than 1 GB of memory, no loops of runs, no 4K or 8K material beyond a single short case. Take down what you started: no process of yours stays running. If `sysctl -n kern.memorystatus_level` is below 25, wait before anything heavy.
- `AMVON_ONLY=ShowUI scripts/w build` · `… test [Class [test]]` · `… snap <workspace> <out.png> --mode show --open Song --slide 2` (options: `src/App/main.cpp`). It builds the app with your module alone into `.build/ShowUI`. Other parts: `AMVON_ONLY=Render` builds the libraries without features. Without `AMVON_ONLY` everything is built: only the coordinating session does that. The first build takes a minute, later ones seconds. `AMVON_RELEASE=1` makes an optimised one for measuring.
- Files are found by themselves: `src/<Module>/*.cpp, *.h`, `qml/*.qml` (→ `qrc:/qt/qml/Amvon/<Module>/X.qml`, importable as `Amvon.<Module>`), `resources/**` (→ `:/amvon/<module>/…`), `shaders/*.frag|.vert` (→ `:/amvon/<module>/x.frag.qsb`). `<Something>Win.cpp` is compiled only on Windows, `<Something>Mac.mm` only on the Mac. Extra Qt libraries: `src/<Module>/<Module>.cmake`, for example `find_package(Qt6 REQUIRED COMPONENTS X)` and `target_link_libraries(AmvonShowUI PUBLIC Qt6::X)`. On Windows add system libraries there too (`if(WIN32)`).
- Tests: `tests/<Module>/*.cpp`, see `tests/Tests.h`. Quiet and fast: no windows on the screen, no sound, no network but this computer's own. Test what a user would notice.
- Always look at what you built: take a snapshot, read the PNG, compare with the same page of the Mac app (`AMVON_SILENT=1 AMVON_WORKSPACE=<other temp copy> <main checkout>/.build/debug/Amvon --mode show … --wait 3 --snapshot out.png`; the main checkout is four folders up). A made-up workspace to copy is named in your brief. Never drive the user's screen, and never start a program that shows windows on it.
- Windows-only code cannot be compiled here. Write it against the documentation with care, keep it small and behind an interface that has a simple stand-in on the Mac, and let the coordinating session push: the servers compile it for Windows 10 and 11 with `/W4`. MSVC is stricter: include what you use, no designated initialisers out of order, no GNU extensions, `QStringLiteral` pieces joined with `+` not by juxtaposition with other kinds, no string literal above 16 KB, no nested braced lists with `std::optional` or `std::nullopt` in a `?:` inside (its compiler crashes on them), no parameter named like a macro of `windows.h` (`near`, `far`, `small`, `interface`, `min`, `max`).

## Architecture
`ProFormat` (`.pro` files) → `Core` (models, `Workspace`, `PresentationDocument`, `LiveState`, `CommandCenter`, `UIRegistry`, `AppContext`) → `Design` (QML pieces and icons) → `Render` (text, slides, live values, `SlideThumbnail`, `OutputView`) → feature modules → `App` (windows, shell, menus, shortcuts). Names are those of the Mac app: look for `Theming.fit` and you find `theming::fit`.

- Feature modules never include each other. They talk through `AppContext::instance()` (in QML `App`, from `import Amvon.Core`): `App.commands.perform({nextSlide: {}})`, `App.live`, `App.workspace`, `App.ui`.
- A module has `Module.h/.cpp` with `make<Name>()`; `activate` registers command handlers, views (`ui()->add(slot, id, title, symbol, qrcUrl, order)`), menus. Slots, ids, orders and shortcuts as on the Mac; ⌘ becomes Ctrl, ⌥ Alt; avoid Ctrl+Alt+letter (AltGr types letters on many keyboards) and what Windows keeps for itself (Alt+F4, Alt+Space, Win+…).
- Logic in C++, QML only shows it: lists are `QAbstractListModel`s with fine-grained changes (never a reset for one changed row), state is `QObject` properties. No JavaScript logic beyond a few lines.
- Values (`ProSlide`, `MediaItem`, …) are plain, implicitly shared, thread-safe to copy. Change a document only with `PresentationDocument::edit`.
- `LiveState`: one signal per value, `settled` once after a burst. Ticking values have their own signals: connect only what you show.

| Folder | Owner |
|---|---|
| `src/Render`: `RichText`, `TextLayout`, `ElementStyle`, `SlideRenderer`, `Theming`, `TextFit`, `SlideClip`, `SlideThumbnail`; `qml/TextFitFields`, `BoxCanvas`, `MediaChoiceMenu` | session Text and slides |
| `src/Render`: `LiveValues`, `Builds`, `Stage*`, `Output*`, transitions, scrolling text; `src/Screens` (output windows, NDI, screen setup, Looks, masks, stage editor) | session Screens |
| `src/ShowUI` | session Show |
| `src/EditorUI` | session Editor |
| `src/MediaAudio` (media, sound, DJ, video inputs, effects, recording, browser) | session Media |
| `src/LiveTools` (timers, props, macros) and `src/Automation` (HTTP/WebSocket API, web remote, MIDI, OSC, calendar, timeline, timecode) | session Control |
| `src/Interchange` (import/export, ProPresenter library, Bible, media relink, backups) | session Bible and import |
| `src/ProFormat`, `src/Core`, `src/Design`, `src/App`, CMake, scripts, packaging | coordinating session |

Need something in a folder that is not yours: a small additive change (a new function, a new property), built and committed at once by itself and named in your report. Never rename or change what is there. Bigger wishes: write to the coordinating session.

## Windows
- 100–300 % scaling, screens of different scaling, screens that come and go while the show runs. Sizes in QML are logical; pictures are drawn for `devicePixelRatio`.
- Paths: `files::standard` for keeping, `files::same` for comparing (letters of any case), `files::safeName` for names (`con`, `a:b`, trailing dots), `QDir::toNativeSeparators` for showing. Long and non-Latin paths work everywhere through Qt; do not use the ANSI functions of Windows. A virus scanner may hold a fresh file for a moment: write with `files::write`, which tries again.
- Words people know from Windows: “Recycle Bin”, “Show in File Explorer”, “Settings”, “Ctrl”, not “Trash”, “Finder”, “Preferences”, “⌘”. `Fonts.main` in QML is “Ctrl+” there and “⌘” here.
- Shortcuts go by the place of the key (`KeyShortcut`), so they work with a Russian or Armenian keyboard. Menu shortcuts are carried out by `App/Shortcuts`; in QML lists handle `Keys` and compare `Fonts.shortcut(...)`, not letters.
- Text input: right-click menu, Ctrl+Backspace, emoji panel and input methods work in `TextBox`; use it.
- The screen saver and sleep stay away while outputs are on; nothing of Windows (taskbar, notifications) may lie over an output.
- D3D11 through Qt's RHI; shaders are written once and compiled by `qt_add_shaders`.

## Speed
- Showing a slide has to take less than a frame of the main thread. Drawing, decoding, reading and writing files: other threads.
- Scrolling the slides with a video in the background: no frame above 16 ms. Delegates light (reuse items, few bindings, no `layer.enabled`, no blur, no shadows while scrolling), pictures drawn once and kept.
- Qt lets the main thread wait for the display of every window it hands a change to. Windows of outputs have a `Handover` (`src/Screens/Outputs`) that avoids it; a new kind of window that moves by itself needs one too.
- Nothing polls. Timers run only while something moves.
- 8 GB computers with a weak graphics chip are common in churches: one decoder per video however many outputs show it, no copies through the processor for what stays on the graphics chip.

## Interface
`../docs/DESIGN.md` is binding, and the result looks like the Mac app beside it. Use `import Amvon.Design`: `DS` (colours, fonts, spacing, motion), `Panel`, `PanelHeader`, `Card`, `ListRow`, `Field`, `SectionLabel`, `Segments`, `Toggle`, `SlimSlider`, `DSButton`, `IconButton`, `TextBox`, `NumberBox`, `Select`, `ColorWell`, `ShortcutBox`, `DSMenu`/`DSMenuItem`/`DSMenuSeparator`, `Popover`, `Modal`, `Ask`, `EmptyState`, `Chip`, `Symbol`, `Tip`, `ScrollColumn`, `SlimScrollBar`, `WheelScroll`, `ResizeGap`. Never a literal colour, radius or font. English wording, sentence case, the same words as on the Mac except the Windows ones above. Margins in narrow panels matter: 16 at the sides, nothing touching an edge. Every action by keyboard or menu; tooltips and accessible names on icon buttons; empty states that say what to do next. Right-click menus as on the Mac.

## Several sessions share this folder
- Commit often and only your own paths: `git add <paths> && git commit -m "…" -- <paths>` (from the folder `windows`, branch `windows`). Never `git add -A`, `stash`, `checkout`, `reset`, `restore`, `clean`, `rebase`, `push`, or another branch. If the index is locked, try again. End messages with the attribution line your instructions give.
- Someone else's file does not compile: wait a minute and build again before you touch it.
- Temporary files outside the repository, in a folder of your own.
