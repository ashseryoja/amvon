#pragma once
#include "Bible/BibleSite.h"
#include "Bible/Scripture.h"
#include "Core/Models.h"
#include "Lyrics.h"
#include "Report.h"

namespace amvon {

struct ExportOptions {
    enum class Format { Pro, Bundle, Text, Pdf, Png };
    Format format = Format::Pro;
    int width = 1920, perPage = 1;
    bool groupNames = true, includesMedia = true, transparent = false, skipsDisabled = true;
    /// Show the slides as this screen does in the live Look, instead of in their own style.
    bool usesLook = true;
    template<class V, class S> static void fields(V &v, S &s)
    {
        v("format", s.format); v("width", s.width); v("perPage", s.perPage); v("groupNames", s.groupNames); v("includesMedia", s.includesMedia); v("transparent", s.transparent); v("skipsDisabled", s.skipsDisabled); v("usesLook", s.usesLook);
    }
    bool operator==(const ExportOptions &) const = default;
};
/// How slides of PowerPoint arrive: with every box in its place, or only their words.
enum class SlideMode { Layout, Text };

/// Reads what can be read and leaves the rest as it is.
struct Lenient {
    QJsonObject o;
    template<class T> void operator()(const char *key, T &v)
    {
        const auto i = o.constFind(QLatin1String(key));
        if (i == o.constEnd() || i->isNull()) return;
        T t = v;
        if (json::read(QJsonValue(*i), t)) v = std::move(t);
    }
};
struct InterchangeSettings {
    enum class Schedule { Off, Hourly, Daily, Weekly };
    Schedule backupSchedule = Schedule::Daily;
    int backupLimit = 14;
    bool backupIncludesMedia = false;
    std::optional<QString> backupFolder;
    LyricOptions lyrics;
    std::optional<ThemeReference> lyricTheme;
    QString library;
    ExportOptions exports;
    ScriptureOptions scripture;
    SlideMode powerPoint = SlideMode::Layout;
    bool fillsPictures = false;
    ConflictPolicy filePolicy = ConflictPolicy::KeepBoth;
    std::optional<QUuid> bible, secondBible;
    QStringList recentPassages, mediaFolders;
    QString bibleSite = BibleSite::home();

    template<class V, class S> static void parts(V &v, S &s)
    {
        v("backupSchedule", s.backupSchedule); v("backupLimit", s.backupLimit); v("backupIncludesMedia", s.backupIncludesMedia); v("backupFolder", s.backupFolder);
        v("lyrics", s.lyrics); v("lyricTheme", s.lyricTheme); v("library", s.library); v("export", s.exports); v("scripture", s.scripture);
        v("powerPoint", s.powerPoint); v("fillsPictures", s.fillsPictures); v("filePolicy", s.filePolicy);
        v("bible", s.bible); v("secondBible", s.secondBible); v("recentPassages", s.recentPassages); v("mediaFolders", s.mediaFolders); v("bibleSite", s.bibleSite);
    }
    QJsonValue toJson() const { json::Writer w; parts(w, *this); return w.o; }
    /// Whatever cannot be read, for example from a later version, gets its default. The rest stays.
    bool fromJson(const QJsonValue &j)
    {
        if (!j.isObject()) return false;
        Lenient r{j.toObject()};
        parts(r, *this);
        return true;
    }
    bool operator==(const InterchangeSettings &) const = default;
};
QString title(InterchangeSettings::Schedule s);
/// Seconds between two backups; 0 for never.
double interval(InterchangeSettings::Schedule s);

} // namespace amvon

AMVON_NAMES(amvon::ExportOptions::Format, {ExportOptions::Format::Pro, "pro"}, {ExportOptions::Format::Bundle, "bundle"}, {ExportOptions::Format::Text, "text"}, {ExportOptions::Format::Pdf, "pdf"}, {ExportOptions::Format::Png, "png"})
AMVON_NAMES(amvon::SlideMode, {SlideMode::Layout, "layout"}, {SlideMode::Text, "text"})
AMVON_NAMES(amvon::InterchangeSettings::Schedule, {InterchangeSettings::Schedule::Off, "off"}, {InterchangeSettings::Schedule::Hourly, "hourly"}, {InterchangeSettings::Schedule::Daily, "daily"}, {InterchangeSettings::Schedule::Weekly, "weekly"})
