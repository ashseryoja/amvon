#pragma once
#include "Interchange/Settings.h"
#include "Interchange/Work.h"
#include "ProFormat/Pro.h"

namespace amvon {

QString title(ExportOptions::Format f);
QString help(ExportOptions::Format f);
QString symbol(ExportOptions::Format f);

/// A slide as it is exported: its look, and the background that would be on air with it.
struct ExportSlide { QString group, name; ProSlide slide; QString media; bool isVideo = false; };

/// Writes presentations in formats of other programs. Works in any thread.
namespace exporter {
/// Slides in running order. A background stays until another one replaces it or a clear action removes it, as in a live show.
/// `verses`: the look of Bible verses, if they have one of their own. `mediaFolder`: where files are looked for that are not at their place.
QList<ExportSlide> slides(const ProPresentation &p, const std::optional<ProSlide> &theme, const std::optional<ProSlide> &verses, const QString &mediaFolder, bool skipsDisabled = true);
QString text(const ProPresentation &p, bool groupNames = true, bool skipsDisabled = true);
/// Writes numbered pictures into a new folder and returns it.
QString pictures(const QList<ExportSlide> &slides, const QString &name, const QString &parent, const ExportOptions &o, const QString &mediaFolder, const StopSign &sign = {}, const ProgressReport &progress = {});
/// One slide per page, or a sheet of several with group names, for musicians and the sound desk.
void pdf(const QList<ExportSlide> &slides, const QString &title, const QString &path, const ExportOptions &o, const QString &mediaFolder, const StopSign &sign = {}, const ProgressReport &progress = {});
}

} // namespace amvon
