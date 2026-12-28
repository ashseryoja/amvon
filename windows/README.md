<div align="center">

<img src="../docs/images/icon.png" width="96" alt="Amvon icon">

# Amvon for Windows

**Slides, lyrics, media and Bible verses on every screen, live.**

The same program as the Mac app, for Windows 10 and 11.

</div>

## Install

1. Open the newest green run under [Actions → Windows](https://github.com/ashseryoja/amvon/actions/workflows/windows.yml?query=branch%3Awindows) and download **Amvon for Windows** at the bottom of the page (a GitHub account is needed).
2. Unpack it and start `Amvon-1.0.0-Setup.exe`.
3. Windows may show “Windows protected your PC”, because the program is not signed. Choose **More info → Run anyway**.

No administrator password is needed. `Amvon\Amvon.exe` in the same download starts without installing.

| You need | For |
|---|---|
| Windows 10 (version 1809) or Windows 11, 64-bit | everything |
| A graphics chip with DirectX 11 | smooth video on several screens |
| [NDI Tools or Runtime](https://ndi.video/tools/) | sending screens over the network |
| Microsoft Edge WebView2 (part of Windows 11, on most computers with Windows 10) | the web browser on screen |

## Bring your songs

- **From ProPresenter:** File → Import from ProPresenter… Media stays where it is and is played from there.
- **From Amvon on a Mac:** make a backup there (File → Back up now) and restore it here on the page Backups. File → Find missing media… looks for videos and pictures that lie somewhere else on this computer.
- **Fonts** are not inside the files. Install the ones your songs use on this computer too, also those that come with macOS. Without them Windows shows a similar font. The editor says when the font of a text is not installed.

Everything is kept in `%LOCALAPPDATA%\Amvon`. Removing the program leaves it there.

## Different from the Mac

Shortcuts use Ctrl instead of ⌘. A few letters changed, because Windows or its keyboards need the old ones. The menus show every shortcut.

| Action | Keys |
|---|---|
| Audience, stage, all screens off | Ctrl+Shift+1, 2, 0 |
| Configure screens, edit Looks | Ctrl+Shift+D, Ctrl+Shift+L |
| Undo, redo | Ctrl+Z, Ctrl+Y |
| Settings | Ctrl+, |

## Build

It is C++20 with Qt 6.12, and needs nothing else. With Visual Studio 2022, CMake, Ninja and Qt 6.12.1 (`scripts\get-qt.ps1` fetches it):

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:\Qt\6.12.1\msvc2022_64
cmake --build build
powershell -File scripts\package.ps1 -Qt C:\Qt\6.12.1\msvc2022_64
```

The code is described in [CLAUDE.md](CLAUDE.md). Every push to the branch `windows` is built and tested on Windows, and the program is installed, started and removed there.
