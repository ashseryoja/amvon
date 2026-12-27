# Amvon: медиа, звук и запись

## Background
Amvon is the user's own native Mac app (Swift, SwiftUI/AppKit) with the capabilities of ProPresenter, reading and writing its `.pro` files. The foundation is on `main`; seven sessions each build one module at the same time in this one shared folder, and a coordinating session puts everything together. `CLAUDE.md` holds the binding rules, build commands and architecture; `SPEC.md` (Russian) is the full specification. The user speaks Russian: write to them in Russian. Name, look, icons and wording are our own; only capabilities and behaviour are reproduced. You may look at how things work in ProPresenter (bundle `com.renewedvision.propresenter`, installed here) with the background computer-use tools `app_*`: request access yourself, work in the background only, hold the app briefly and call `app_release` right after, because other sessions need it too. It is the user's real production program: observe only. Never switch Audience or Stage on, never trigger slides or media, never edit, create, move or delete their content or settings. If access is refused or busy, carry on from `SPEC.md`.

## Task
Build the `MediaAudio` module in `Sources/MediaAudio` with tests in `Tests/MediaAudioTests`. Read `CLAUDE.md`, then `SPEC.md` sections 2, 3, 6 and 8, then `Sources/Core` and `Sources/Render/OutputView.swift`.

Deliver, fully working:
- `MediaSurfaceProvider`: one `AVPlayer` per live item shared by all outputs, so every screen stays in step; images; live camera and capture inputs. Set `context.mediaSurfaces` in `activate`. Watch `live.media`, `live.audio` and `live.videoInput` and start, crossfade, loop, stop and release players accordingly, including soft loop, in and out points, end behaviour and volume. Handle missing and damaged files with a visible message and no crash.
- Media bin (slot `bottom`): playlists and folders, import by drag and by file picker, grid and list with thumbnails, duration, missing-file mark, relink, reorder, search, size control; click to play, as background or foreground.
- Media inspector: scaling (fit, fill, stretch, fit with blurred background), playback mode, in/out points with a scrubber, volume, flip, colour effects through Core Image (brightness, contrast, saturation, hue, blur, tint, black and white, sepia, vignette), named effect presets, markers that run commands. If `MediaItem` needs more fields, add optional ones so saved files keep loading, and test that.
- Transport (slot `transport`): play, pause, seek, jump back and forward, elapsed and remaining time for video and audio, next marker; publish `live.videoRemaining` and `live.audioRemaining`.
- Audio bin (slot `tool`): playlists, play next, shuffle, loop, fade in and out, master volume, and choice of output device.
- Video inputs: list cameras and capture devices, name them, set scaling, link an audio input. Ask for camera or microphone access only when the user turns one on. The app bundle gets its usage texts at packaging: list the Info.plist keys you need in your report.
- Recording: write the audience output of a chosen screen with audio to a `.mov` or `.mp4` through AVFoundation, with resolution, bitrate and folder settings, elapsed time, dropped-frame count and disk space warning; handles `Command.record`. RTMP streaming needs an encoder library that is not installed: leave it out and say so.
- Settings page for audio and recording.

Test with short clips and tones you generate yourself with AVFoundation; keep them out of the repo. Do not play sound out loud during development: mute or use a null output. Do not use the user's own media, camera or microphone.

Done means: `AMVON_ONLY=MediaAudio scripts/sw build` and `AMVON_ONLY=MediaAudio scripts/sw test` pass, tests cover playback modes, crossfade, remaining time, missing files, relinking and a short recording that is read back and checked, you looked at snapshots of every view and fixed what looked wrong, and your files are committed on `main` the way `CLAUDE.md` describes for a shared folder. Finish with a short report: what works, what does not, any changes outside your module.
