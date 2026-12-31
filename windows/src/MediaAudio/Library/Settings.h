#pragma once
#include "Core/Workspace.h"
#include <QObject>
#include <QSize>
#include <QUrl>

namespace amvon {

struct EffectPreset {
    QUuid id = QUuid::createUuid();
    QString name;
    MediaEffects effects;
    template<class V, class S> static void fields(V &v, S &s) { v("id", s.id); v("name", s.name); v("effects", s.effects); }
    bool operator==(const EffectPreset &) const = default;
    static const QList<EffectPreset> &builtIn();
};

struct RecordingSettings {
    enum class Codec { H264, Hevc, ProRes };
    enum class Container { Mov, Mp4 };
    /// Nothing follows the first audience screen; `height` 0 keeps the screen's own size; `megabits` 0 picks a rate for the size.
    std::optional<QUuid> screen;
    int height = 0, frameRate = 30;
    Codec codec = Codec::H264;
    Container container = Container::Mov;
    double megabits = 0;
    std::optional<QString> folder;
    bool includesAudio = true;
    int audioKilobits = 192;
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("screen", s.screen); v("height", s.height); v("frameRate", s.frameRate); v("codec", s.codec); v("container", s.container); v("megabits", s.megabits); v("folder", s.folder);
        v("includesAudio", s.includesAudio); v("audioKilobits", s.audioKilobits);
    }
    bool operator==(const RecordingSettings &) const = default;
    QString folderPath() const;
    /// ProRes, chosen on a Mac, cannot be written here: the file gets H.264 then.
    Codec usedCodec() const { return codec == Codec::ProRes ? Codec::H264 : codec; }
    QSize size(const ProSize &screen) const;
    double bitsPerSecond(const QSize &s) const;
};

enum class WebSearch { YouTube, Google };
namespace web {
QString title(WebSearch s);
QUrl home(WebSearch s);
QUrl results(WebSearch s, const QString &words);
/// An address opens, anything else is searched for. Nothing for addresses a browser here must not open, such as files.
std::optional<QUrl> url(WebSearch s, const QString &typed);
}

struct MediaSettings {
    double masterVolume = 1;
    std::optional<QString> outputDevice;
    double jump = 15;
    /// Seconds: from one track into the next, at a track's start from silence, and when audio is cleared.
    double crossfade = 2, fadeIn = 0, fadeOut = 1.5;
    MediaScaling importScaling = MediaScaling::Fill;
    PlaybackMode importPlayback = PlaybackMode::Loop;
    bool importForeground = false;
    PlaybackMode audioPlayback = PlaybackMode::Next;
    Transition transition{Transition::Kind::Dissolve, 1};
    double thumbnailWidth = 132;
    bool showsList = false;
    /// The column with the playlists is folded away.
    bool hidesLists = false;
    /// What was open last: the playlist of the media and of the audio, and the folders that are closed.
    std::optional<QUuid> mediaList, audioList;
    QStringList closedFolders;
    /// Where the browser looks for words that are no address.
    WebSearch webSearch = WebSearch::YouTube;
    RecordingSettings recording;
    /// Keys of the DJ panel that belong to no playlist.
    QMap<QString, KeyShortcut> djKeys{{QStringLiteral("next"), KeyShortcut(45, KeyShortcut::Control)}, {QStringLiteral("stop"), KeyShortcut(29, KeyShortcut::Control)}};
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("masterVolume", s.masterVolume); v("outputDevice", s.outputDevice); v("jump", s.jump); v("crossfade", s.crossfade); v("fadeIn", s.fadeIn); v("fadeOut", s.fadeOut);
        v("importScaling", s.importScaling); v("importPlayback", s.importPlayback); v("importForeground", s.importForeground); v("audioPlayback", s.audioPlayback); v("transition", s.transition);
        v("thumbnailWidth", s.thumbnailWidth); v("showsList", s.showsList); v("hidesLists", s.hidesLists); v("mediaList", s.mediaList); v("audioList", s.audioList); v("closedFolders", s.closedFolders); v("webSearch", s.webSearch); v("recording", s.recording); v("djKeys", s.djKeys);
    }
    bool operator==(const MediaSettings &) const = default;
};
/// What only this computer has: names of sound cards are different on every one, and a workspace may move.
struct MediaHere {
    std::optional<QString> outputDevice;
    template<class V, class S> static void fields(V &v, S &s) { v("outputDevice", s.outputDevice); }
    bool operator==(const MediaHere &) const = default;
};

/// Settings and effect presets of one workspace.
class SettingsBox : public QObject {
    Q_OBJECT
public:
    explicit SettingsBox(Workspace *w);
    const MediaSettings &value() const { return now; }
    /// `box.edit([](auto &s) { s.jump = 10; })`
    template<class F> void edit(F change) { auto v = now; change(v); if (v == now) return; now = v; store.set({v}); emit changed(); }
    const QList<EffectPreset> &presets() const { return presetStore.items(); }
    void setPresets(const QList<EffectPreset> &l) { presetStore.set(l); }
    /// The sound card, by the identifier it has on this computer. The one a Mac chose for the same workspace stays in its file.
    std::optional<QString> outputDevice() const { return here.items().isEmpty() ? std::nullopt : here.items().first().outputDevice; }
    void setOutputDevice(const std::optional<QString> &id) { if (id == outputDevice()) return; here.set({MediaHere{id}}); emit changed(); }
    void save() { store.flush(); presetStore.flush(); here.flush(); }
signals:
    void changed();
    void presetsChanged();
private:
    Store<MediaSettings> store;
    Store<EffectPreset> presetStore;
    Store<MediaHere> here;
    MediaSettings now;
};

} // namespace amvon

AMVON_NAMES(amvon::RecordingSettings::Codec, {RecordingSettings::Codec::H264, "h264"}, {RecordingSettings::Codec::Hevc, "hevc"}, {RecordingSettings::Codec::ProRes, "proRes"})
AMVON_NAMES(amvon::RecordingSettings::Container, {RecordingSettings::Container::Mov, "mov"}, {RecordingSettings::Container::Mp4, "mp4"})
AMVON_NAMES(amvon::WebSearch, {WebSearch::YouTube, "youtube"}, {WebSearch::Google, "google"})
