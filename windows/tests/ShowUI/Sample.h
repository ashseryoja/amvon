#pragma once
#include "Render/RichText.h"
#include "Render/SlideRenderer.h"
#include "ShowUI/AutoAdvance.h"
#include "ShowUI/Desk.h"
#include "ShowUI/LibraryModel.h"
#include "ShowUI/ShowKeys.h"
#include "ShowUI/ShowModel.h"
#include "Tests.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLinearGradient>
#include <QPainter>

// Made-up songs and a workspace in a temporary folder.

namespace amvon::tests {

inline QByteArray rtf(const QString &s, double size = 90, const ProColor &color = ProColor::white())
{
    TextStyle t;
    t.character.font = QStringLiteral("HelveticaNeue-Medium");
    t.character.size = size;
    t.character.color = color;
    t.paragraph.alignment = ProElement::Alignment::Center;
    return RichText(s, t).rtf();
}
inline ProCue slide(const QString &words)
{
    auto c = ProCue::blank(ProSize{1920, 1080});
    auto s = *c.slide();
    s.setElements({ProElement(QStringLiteral("Original"), {120, 290, 1680, 500}, rtf(words))});
    c.setSlide(s);
    return c;
}
struct Part { QString name; QStringList words; };
/// A presentation from group names and the words of their slides.
inline ProPresentation song(const QString &name, const QList<Part> &parts, const QList<NamedColor> &colors = {})
{
    ProPresentation p(name);
    p.groups.clear();
    p.cues.clear();
    for (const auto &part : parts) {
        ProGroup g(part.name, ProColor(0.4, 0.4, 0.45));
        for (const auto &c : colors) if (c.name == part.name) { g.setColor(c.color); if (c.key) g.setHotKey(ProKey::code(*c.key)); break; }
        QStringList ids;
        for (const auto &w : part.words) { p.cues.append(slide(w)); ids.append(p.cues.last().id()); }
        g.setCueIDs(ids);
        p.groups.append(g);
    }
    return p;
}
/// "Verse:a,b Chorus:c" makes the groups Verse and Chorus with these slides.
inline ProPresentation brief(const QString &name, const QString &outline)
{
    QList<Part> parts;
    for (const auto &g : outline.split(u' ', Qt::SkipEmptyParts)) parts.append({g.section(u':', 0, 0), g.section(u':', 1).split(u',')});
    return song(name, parts);
}
inline QString wordsOf(const ProCue &c) { const auto s = c.slide(); return s && !s->elements().isEmpty() ? RichText::plain(s->elements().first()) : QString(); }
inline QString outline(const ProPresentation &p)
{
    QStringList l;
    for (const auto &g : p.groups) { QStringList w; for (const auto &id : g.cueIDs()) w.append(wordsOf(*p.cue(id))); l.append(g.name() + u':' + w.join(u',')); }
    return l.join(u' ');
}
/// Words in running order.
inline QString running(const ProPresentation &p, const std::optional<QString> &arrangement = {}) { QStringList l; for (const auto &s : p.sequence(arrangement)) l.append(wordsOf(s.cue)); return l.join(u','); }
inline QString idOf(const ProPresentation &p, const QString &words) { for (const auto &c : p.cues) if (wordsOf(c) == words) return c.id(); return {}; }
inline QStringList groupIDs(const ProPresentation &p) { QStringList l; for (const auto &g : p.groups) l.append(g.id()); return l; }
inline QStringList groupNames(const ProPresentation &p) { QStringList l; for (const auto &g : p.groups) l.append(g.name()); return l; }
inline ProPresentation reread(const ProPresentation &p) { return *ProPresentation::parse(p.encoded()); }
inline NamedColor kind(const QString &name, const ProColor &c = ProColor::white(), const std::optional<QString> &key = {}) { NamedColor n; n.name = name; n.color = c; n.key = key; return n; }
inline bool save(const ProPresentation &p, const QString &path) { QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(p.encoded()) > 0; }
inline ProPresentation load(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? *ProPresentation::parse(f.readAll()) : ProPresentation(); }

/// A quiet gradient, drawn here so that no outside picture is needed.
inline QString picture(const QString &path, const QColor &a = QColor(26, 51, 87), const QColor &b = QColor(219, 133, 87))
{
    QImage i(1600, 900, QImage::Format_RGB32);
    QPainter p(&i);
    QLinearGradient g(0, 900, 1600, 0);
    g.setColorAt(0, a);
    g.setColorAt(1, b);
    p.fillRect(i.rect(), g);
    p.end();
    i.save(path);
    return path;
}

struct Place {
    QTemporaryDir folder;
    Workspace ws{folder.path()};
    AppContext context{&ws};
    LiveState &live = *context.live();
    std::unique_ptr<ShowModel> model;
    explicit Place(bool withModel = true)
    {
        desk::useOwnClipboard();
        if (withModel) model = std::make_unique<ShowModel>(&context);
    }
    ~Place() { model.reset(); }

    LibraryModel &lib() const { return *model->library; }
    QString main() const { return ws.libraries().first().path; }
    /// Writes a presentation into the first library, or another one, and opens it.
    PresentationDocument *open(const ProPresentation &p, const QString &library = {})
    {
        const QString path = (library.isEmpty() ? main() : library) + u'/' + p.name() + QStringLiteral(".pro");
        if (!save(p, path)) return nullptr;
        auto *d = context.documents()->document(path);
        context.documents()->setCurrent(d);
        return d;
    }
    static QString words(const std::optional<LiveSlide> &s) { return s && !s->slide.elements().isEmpty() ? RichText::plain(s->slide.elements().first()) : QString(); }
    QString onAir() const { return words(live.slide()); }
    QString announced() const { return words(live.announcement()); }
    /// The slide with these words in the open presentation.
    SlideEntry at(const QString &w) const { for (const auto &e : model->slides->list()) if (wordsOf(e.info->cue) == w) return e; return {}; }
    QString shown() const { QStringList l; for (const auto &e : model->slides->list()) l.append(wordsOf(e.info->cue)); return l.join(u','); }
};
/// Fills a workspace with neutral content of our own for looking at the pages: the same as the tests of the Mac app make.
void fill(AppContext &c);
/// Lets changes that arrive on the next turn of the loop arrive.
inline void settle(int ms = 5) { QTest::qWait(ms); }

} // namespace amvon::tests
