<div align="center">

<img src="docs/images/icon.png" width="112" alt="Amvon icon">

# Amvon

**Slides, lyrics, media and Bible verses on every screen, live.**

A native Mac app for churches, concerts and events.
It opens and saves ProPresenter `.pro` files.

![macOS 14+](https://img.shields.io/badge/macOS-14%2B-111?logo=apple)
![Swift 6](https://img.shields.io/badge/Swift-6-111?logo=swift)
![No dependencies](https://img.shields.io/badge/dependencies-none-111)

[Features](#features) · [Get started](#get-started) · [Shortcuts](#shortcuts) · [Development](#development)

</div>

![The main window: songs on the left, slides in the middle, what the audience sees on the right](docs/images/main.webp)

## Why Amvon

- **Your songs stay yours.** `.pro` files are edited in place. Everything Amvon does not know is kept, so ProPresenter can still open them.
- **Made for live work.** One click or key puts a slide on screen. Red always means "the audience sees this".
- **Private.** No account, no tracking, no network use until you ask for it.

## Features

| | |
|---|---|
| **Slides and lyrics** | Libraries, playlists, colour-coded groups, arrangements, search in every word, quick edit right in the grid |
| **Editor** | Text, shapes, pictures, builds, themes, text that sizes itself to its box |
| **Screens** | Any number of audience and stage screens, mirroring, grids, edge blending, corner pinning, masks |
| **NDI®** | Send any screen over the network, up to 4K at 60 fps, with sound and transparency |
| **Looks** | Choose which layers each screen shows and switch between presets |
| **Bible** | Type a book, chapter and verse, press Return, and it is on screen |
| **Media** | Videos, pictures, cameras, effects, recording, and a web browser that can go on screen |
| **DJ** | Music playlists on shortcuts. A walk-on track plays, then the background music returns by itself |
| **Live tools** | Timers, props and macros |
| **Automation** | Phone remote, HTTP and WebSocket API, MIDI, OSC, timecode, timeline, calendar |
| **Import** | ProPresenter libraries, PowerPoint, Word, PDF, plain text, QLab playlists |

<table>
<tr>
<td width="50%"><img src="docs/images/screens.webp" alt="Screen setup with an NDI signal"></td>
<td width="50%"><img src="docs/images/looks.webp" alt="Looks: a table of layers and screens"></td>
</tr>
<tr>
<td align="center">Set up screens and NDI signals</td>
<td align="center">Decide what each screen shows</td>
</tr>
</table>

![The slide editor](docs/images/editor.webp)

## Get started

There is no ready-made download yet, so you build the app yourself. It takes a few minutes.

**You need** macOS 14 or later and Apple's command line tools with Swift 6. Full Xcode is not required.

```bash
xcode-select --install
```

```bash
git clone https://github.com/ashseryoja/amvon.git
cd amvon
scripts/package
open dist/Amvon.app
```

**First steps**

1. Bring in your songs: **File → Import from ProPresenter…**, or drop files into the library.
2. Choose where to show them: **Screens → Configure screens…**
3. Turn on **Audience** at the top right and click a slide.

> [!NOTE]
> NDI needs the free [NDI Tools](https://ndi.video/tools/) on the same Mac. Bible texts are not included: import your own in USFM, OSIS, Zefania XML or SoftProjector format.

## Shortcuts

| Key | What it does |
|---|---|
| <kbd>Space</kbd> <kbd>→</kbd> <kbd>←</kbd> | Next and previous slide |
| <kbd>F1</kbd> | Clear everything |
| <kbd>F2</kbd> <kbd>F3</kbd> | Clear the slide, clear the media |
| <kbd>⌘1</kbd> <kbd>⌘2</kbd> <kbd>⌘3</kbd> <kbd>⌘4</kbd> | Show, Edit, Bible, Browser |
| <kbd>⌘E</kbd> | Quick edit of the selected slide |
| <kbd>⌘F</kbd> | Find songs and words |
| <kbd>⌥⌘1</kbd> <kbd>⌥⌘2</kbd> | Audience and stage on or off |
| <kbd>⌥⌘0</kbd> | Turn all outputs off |

## Development

```bash
scripts/sw build
scripts/sw test --filter CoreTests
```

The app is split into modules that never import each other. They talk through `AppContext` in `Core`.

| Module | What is inside |
|---|---|
| `ProFormat` | Reading and writing `.pro` files without losing anything |
| `Core` | Models, storage, the live state, commands |
| `Render` | Drawing slides, themes, design system |
| `ShowUI` | Libraries, playlists, the slide grid |
| `EditorUI` | Slide and theme editor |
| `Screens` | Outputs, NDI, Looks, stage layouts, masks |
| `MediaAudio` | Media, audio, DJ, recording, browser |
| `LiveTools` | Timers, props, macros |
| `Automation` | API, phone remote, MIDI, OSC, timeline |
| `Interchange` | Import, export, Bible, backups |

**More to read:** [network API](docs/API.md) · [design rules](docs/DESIGN.md) · [full specification, in Russian](SPEC.md) · [working rules](CLAUDE.md)

## Status

Amvon is young. It has more than 600 automated tests, but try it with your own songs and screens before relying on it at an event.

Not available: SDI and Syphon outputs, interlaced formats.

## License

No license has been chosen yet. Until then all rights are reserved.

## Credits

Interface font: [Unbounded](https://github.com/w3f/unbounded), [SIL Open Font License](Sources/Render/Resources/Unbounded-OFL.txt).

Amvon is an independent project. It is not affiliated with or endorsed by Renewed Vision, Vizrt or Figure 53. ProPresenter is a trademark of Renewed Vision. NDI® is a registered trademark of Vizrt NDI AB. QLab is a trademark of Figure 53.
