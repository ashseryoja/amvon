# Design

Dark, minimal, glassy. The direction was chosen by the user after two products they like: black ground, floating panels with an edge lit from above, white as the only accent, capsule and circle controls, wide Unbounded headings, light text. Everything is in `Sources/Render/Design.swift`. See it with sample content: `AMVON_ONLY=Design scripts/sw build && AMVON_ONLY=Design scripts/snap <temp folder> main --gallery` (also `--window looks`, `--window settings`).

## Rules
1. **Use `DS` names only.** No literal colours, font sizes, radii or system button styles in features. Slide content and group colours are the user's and stay as they are.
2. **The shell draws the panel.** Views in slots `sidebar`, `bottom`, `preview`, `transport`, `tool`, modes and windows are already inside a floating panel: draw content only, no own background, no second frame. Never a frame inside a frame: group with space and `SectionLabel`, not with boxes. Cards (`dsCard`) are for things the user picks: slides, media, timers.
3. **White is the accent.** Chosen items are white or white-tinted. Red (`DS.live`) means only "people see this now"; `DS.bad` only destroys or reports an error. `good` and `warn` are for rare status, never decoration.
4. **Hierarchy by strength of ink**, `ink` to `ink4`, not by bold type or size.
5. **One `.primary` button per view**, for the main step. Others are `.ds()` or `.outline`. Symbol-only actions are `IconButton` with a real label. Rare actions go behind `ellipsis`.
6. **Say little.** Sentence case, no exclamation marks, no emoji, no explanatory paragraphs. If a view needs explaining, simplify it. Empty views use `EmptyState` with one line and the first step.
7. **Simple first.** The everyday action is visible; settings sit one step away (popover, inspector, disclosure).
8. **Motion is calm**: `DS.Motion`, opacity and small moves only, no bounce. Respect Reduce Motion.
9. **Live use comes first.** Targets at least 28 points, clear state at arm's length in a dark room, nothing on air changes by hovering.

## Pieces
`PanelHeader` · `SectionLabel` · `Field` (name left, control right) · `Segments` instead of a segmented Picker · `Toggle(…).toggleStyle(.ds)` · `SlimSlider` · `TextField(…).dsField()` · `.dsRow(selected:)` for lists · `.dsCard(selected:live:)` · `Chip` · `Hairline` · `ResizeGap` · `DS.display(size)` headings · `DS.digits(size)` clocks and counters.

Never written again in a module, from `Sources/Render`:
- Fields: `NumberField` (a number with its unit, its range and its step; also one that may stay empty) · `ValueField` (a time, a port, anything that is typed and read) · `NameField` (a name in place; give it `.id(item.id)`) · `NamePrompt` (asks for a name in a popover) · `SearchField` (with `ListCursor` for ↑ ↓ and Return while typing). What is typed counts when typing ends, however it ends; Escape brings the old value back.
- Choices: `Choice` (a menu that shows what is chosen; looks `.field`, `.pill`, `.smallPill`) · `Tick` (a menu item that can be on) · `IconMenu` · `Switch` (without a label of its own) · `TransitionFields` (kind and length) · `FontPicker` · `ColorDot`, `Swatch`.
- Lists: `ListKeys` with `.listKeys` (arrows, Return, Delete, ⌘A, Escape) · `.reorderable` (drag to another place, with the line that shows where) · `.takesDragged` (into a group or a folder) · `.dropPlace` for lists that take other things too. A drag of our own is registered with `NSItemProvider.carry`, or macOS offers it to nobody.
- On a picture: `BoxCanvas` and `SlideBoxes` (boxes that are moved), `Snapping` for the places they stick to and the lines that show it. `SlideThumbnail` for a slide (`waits: true` where it is being edited); `context.mediaFinder` finds the file behind media, `ImageCache` keeps its picture, also the still of a video.
- Menus and windows: `ActionItem` (says what it would do now, grey when that is nothing), `NSWindow.keepPlace` (comes back where it was, never off screen).
- Lists in files, from `Sources/Core`: `Store[id:]`, `Store.binding`, `Store.move`, and `EditedList` for a window that edits a list by name.

`context.postUndoable` says what was just deleted or changed, with a button that takes it back. The same thing has the same name everywhere: such words stand in `Sources/Core/Words.swift`.

### The same in the Windows version
Every QML file of `windows/src/Design/qml` and `windows/src/Render/qml` begins with what it is for and how it is used; `import Amvon.Design`, or `import Amvon.Render` for the second.
- Fields: `NumberBox`, `CountBox` (with a word for none), `ValueBox`, `Seconds`, `Counter` (− and +, for a few), `NameBox`, `NameAsk`, `SearchBox`, `TextBox` (one line), `WordsBox` (several), `ShortcutBox`. All of them stand on `Entry`, so they behave alike.
- Choices: `Choice`, `MenuButton`, `PickList` (long lists, found by typing), `Segments`, `Toggle`, `ColorWell`, `Swatch`, `FontField`, `TransitionFields`, `TextFitFields`.
- Menus: `ListMenu` draws a tree of `MenuRow` (`Core/Menu.h`), made in C++ when the menu opens; `DSMenu` for what never changes.
- Lists: `ListRow`, `Reorder`, `RowList` (`Core/RowList.h`: only what changed moves), `EditedList` (`Core/EditedList.h`).
- On a picture: `BoxCanvas`, `AlignmentLines`; `AppContext::files` finds the files of a slide, `ImageCache` keeps their pictures.
- Windows: `Modal`, `Popover`, `SidePopover`, `Ask`, `WindowPlace` (comes back where it was), `WindowUndo` (Ctrl+Z of its own), `Notice` with `AppContext::postUndoable`.
- Words, numbers and free names: `Core/Words.h`. `scripts/w lint` after a full build finds what QML would only say while it runs.

`DS.guide`, a light blue, belongs to alignment lines alone: they must be seen on any slide and last only as long as the drag.

Lists are `ScrollView` + `LazyVStack` with `.dsRow`, not `List`, whose own background and selection do not fit. Missing a piece? Build it from these in your module and name it in your report.

Mode order: `show` 1, `edit` 2, `bible` 3.

## Fonts
Headings: Unbounded, bundled under the SIL Open Font License (`Sources/Render/Resources/Unbounded-OFL.txt`). Text: Garet if it is installed on the Mac, otherwise the system font slightly widened. The Garet file we have seen is marked "All rights reserved": never add it to the repo. Armenian falls back to the system font.
