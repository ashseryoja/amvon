#pragma once
#include "Tests.h"
#include "Core/Feature.h"
#include "Render/ElementStyle.h"
#include "Render/LiveValues.h"
#include "Render/RichText.h"
#include <QDir>
#include <cmath>

// Made-up slides and a workspace in a temporary folder, for the tests of everything on air.

namespace amvon::tests {

struct Place {
    QTemporaryDir folder;
    Workspace ws{folder.path()};
    AppContext context{&ws};
    LiveState &live = *context.live();
    QUuid screen(bool stage = false) const { for (const auto &s : ws.screens.items()) if (s.isStage == stage) return s.id; return {}; }
};
inline const ProColor red(1, 0, 0), green(0, 1, 0), blue(0, 0, 1);
inline QByteArray words(const QString &s, const QString &font = QStringLiteral("Helvetica"), double size = 80, const ProColor &color = ProColor::white(), ProElement::Alignment a = ProElement::Alignment::Center)
{
    TextStyle t; t.character.font = font; t.character.size = size; t.character.color = color; t.paragraph.alignment = a;
    return RichText(s, t).rtf();
}
inline ProElement textBox(const QString &name, const QByteArray &text, const ProRect &f = {0, 0, 1920, 500}) { return ProElement(name, f, text); }
inline ProElement colorBox(const ProRect &f, const ProColor &c, const QString &name = {}) { ProElement e(name, f); e.setFillEnabled(true); e.setFillColor(c); return e; }
inline ProSlide makeSlide(const QList<ProElement> &e, const std::optional<ProColor> &background = std::nullopt)
{
    ProSlide s(ProSize{1920, 1080});
    s.setElements(e);
    if (background) { s.setDrawsBackground(true); s.setBackground(*background); }
    return s;
}
/// A live source of a text, or of a condition, as files hold it.
inline WireMessage link(int n, const std::function<void(WireMessage &)> &f = {}) { WireMessage m, v; if (f) f(v); m.setMessage(n, v); return m; }
inline ProBuild build(ProBuild::Start s, double delay = 0, const Transition &t = {Transition::Kind::Cut, 0}) { ProBuild b; b.start = s; b.delay = delay; b.transition = t; return b; }
inline bool near(double a, double b, double tolerance = 0.08) { return std::abs(a - b) <= tolerance; }

/// A song with two languages: four slides in the groups "Verse 1" and "Chorus".
inline QString song(Workspace &ws, const QString &name = QStringLiteral("Morning light"))
{
    const QList<std::pair<QString, QString>> verses{{QStringLiteral("Morning light on quiet water"), QStringLiteral("Утренний свет на тихой воде")}, {QStringLiteral("Every colour finds its name"), QStringLiteral("Каждый цвет находит имя")},
        {QStringLiteral("Hold the note and let it go"), QStringLiteral("Держи ноту и отпусти")}, {QStringLiteral("Slowly the whole valley wakes and the river answers with a song that nobody wrote down and everybody somehow knows"), QStringLiteral("Долина просыпается")}};
    ProPresentation p(name);
    p.cues.clear(); p.groups.clear();
    for (const auto &[a, b] : verses) {
        auto c = ProCue::blank(ProSize{1920, 1080});
        auto s = *c.slide();
        s.setElements({textBox(QStringLiteral("Main"), words(a, QStringLiteral("HelveticaNeue"), 90), {100, 120, 1720, 420}), textBox(QStringLiteral("Second"), words(b, QStringLiteral("HelveticaNeue"), 60, ProColor(0.8, 0.85, 1)), {100, 600, 1720, 300})});
        c.setSlide(s);
        p.cues.append(c);
    }
    ProGroup verse(QStringLiteral("Verse 1"), ProColor(0.1, 0.5, 0.6)), chorus(QStringLiteral("Chorus"), ProColor(0.8, 0.4, 0.2));
    verse.setCueIDs({p.cues[0].id(), p.cues[1].id()});
    chorus.setCueIDs({p.cues[2].id(), p.cues[3].id()});
    p.groups = {verse, chorus};
    const QString path = ws.librariesPath() + QStringLiteral("/Default/") + name + QStringLiteral(".pro");
    QDir().mkpath(ws.librariesPath() + QStringLiteral("/Default"));
    files::write(path, p.encoded());
    return path;
}
/// "Second" sits below the edge of the screen, "Main" has a small box and does not shrink its text.
inline ThemeReference theme(Workspace &ws, const QString &name = QStringLiteral("Evening"))
{
    auto main = textBox(QStringLiteral("Main"), words(QStringLiteral("Main text"), QStringLiteral("Georgia-Bold"), 108, ProColor(1, 0.9, 0.7)), {92, 60, 1735, 448});
    main.setCapitalization(ProElement::Capitalization::AllCaps);
    ProTheme::Slide one;
    one.setSlide(makeSlide({textBox(QStringLiteral("Second"), words(QStringLiteral("Second text"), QStringLiteral("HelveticaNeue"), 42), {92, 1190, 1735, 100}), main}));
    one.setName(QStringLiteral("Two languages"));
    ProTheme t;
    t.slides = {one};
    QDir().mkpath(ws.themesPath() + u'/' + name);
    files::write(ws.themesPath() + u'/' + name + QStringLiteral("/Theme"), t.encoded());
    return {name, t.slides[0].id()};
}

} // namespace amvon::tests
