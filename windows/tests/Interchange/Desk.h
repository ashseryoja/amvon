#pragma once
#include "Core/DayTime.h"
#include "Core/Feature.h"
#include "Design/Fonts.h"
#include "Interchange/Interface/BibleFields.h"
#include "Interchange/Interface/BibleLook.h"
#include "Interchange/Interface/BibleModel.h"
#include "Interchange/Interface/SiteModel.h"
#include "Interchange/Interface/WordSearch.h"
#include "Render/FrameRenderer.h"
#include "Render/OutputView.h"
#include "Support.h"
#include <QGuiApplication>
#include <QMimeData>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>

namespace amvon::tests {

/// Forty verses to a chapter, fifty chapters to a book: neutral text, only the numbers are like in a real Bible.
inline Bible gardenText()
{
    Bible b;
    b.name = QStringLiteral("Garden Text"); b.abbreviation = QStringLiteral("GT"); b.language = QStringLiteral("hy");
    auto book = [&](const char *code, const char16_t *name, int chapters, int verses = 40) {
        const QString n = QString::fromUtf16(name);
        Bible::Book x{QString::fromLatin1(code), n, {}};
        for (int k = 1; k <= chapters; ++k) { Bible::Chapter c; for (int v = 1; v <= verses; ++v) c.append({v, n + QStringLiteral(" line %1 %2 by the river").arg(k).arg(v)}); x.chapters.append(c); }
        b.books.append(x);
    };
    book("GEN", u"Ծննդոց", 50); book("JOB", u"Հոբ", 42); book("ISA", u"Եսայի", 66); book("JOL", u"Հովել", 3); book("MRK", u"Մարկոս", 16); book("JHN", u"Հովհաննես", 21);
    book("1CO", u"1 Կորնթացիներին", 16); book("2CO", u"2 Կորնթացիներին", 13); book("1JN", u"1 Հովհաննես", 5); book("JUD", u"Հուդա", 1, 25);
    return b;
}

/// The page in a real, invisible window, driven by key presses as they come from a keyboard.
struct Desk {
    Scratch s;
    Workspace ws{s(QStringLiteral("Workspace"))};
    AppContext c{&ws};
    InterchangeModel m{&c};
    BibleModel &b{*m.bible};
    LiveState &live{*c.live()};
    QQmlEngine engine;
    QQuickWindow w;
    QStringList warnings;
    std::unique_ptr<QObject> page;
    using Entry = BibleFields::Entry;

    explicit Desk(const Bible &text = gardenText(), bool windowed = true)
    {
        static const bool ready = [] { Fonts::load(); return true; }();
        Q_UNUSED(ready)
        c.ui()->setMode(BibleModel::mode);
        m.shelf.discard = [](const QString &p) { QFile::remove(p); };
        m.shelf.add(text, QStringLiteral("x"));
        bool there = false;
        b.start([&] { there = true; });
        until([&] { return there; });
        if (windowed) open();
    }
    ~Desk() { page.reset(); m.settings.flush(); }
    void open()
    {
        engine.addImageProvider(QStringLiteral("symbol"), new SymbolProvider);
        engine.addImageProvider(QStringLiteral("ground"), new GroundProvider);
        QObject::connect(&engine, &QQmlEngine::warnings, &w, [this](const QList<QQmlError> &l) { for (const auto &e : l) warnings.append(e.toString()); });
        w.setGeometry(0, 0, 1200, 760);
        w.contentItem()->setSize({1200, 760});
        QQmlComponent q(&engine, QUrl(QStringLiteral("qrc:/qt/qml/Amvon/Interchange/BiblePage.qml")));
        page.reset(q.create());
        for (const auto &e : q.errors()) warnings.append(e.toString());
        auto *i = qobject_cast<QQuickItem *>(page.get());
        if (!i) { qFatal("%s", qPrintable(warnings.join(u'\n'))); }
        i->setParentItem(w.contentItem());
        i->setSize({1200, 760});
        QFocusEvent in(QEvent::FocusIn, Qt::ActiveWindowFocusReason);
        QCoreApplication::sendEvent(&w, &in);
        b.appear();
        settle();
    }
    template<class F> static bool until(F f, int ms = 5000) { return QTest::qWaitFor(f, ms); }
    void press(int key, const QString &text = {}, Qt::KeyboardModifiers f = {}) { QKeyEvent e(QEvent::KeyPress, key, f, text); QCoreApplication::sendEvent(&w, &e); }
    /// Letters and digits as they are, and ⇥ ⇤ ↩ ↓ ↑ → ← ⤓ ⎋ for the keys. No pauses: faster than anybody types.
    void keys(const QString &s)
    {
        for (const QChar x : s) switch (x.unicode()) {
            case u'⇥': press(Qt::Key_Tab, QStringLiteral("\t")); break;
            case u'⇤': press(Qt::Key_Backtab, {}, Qt::ShiftModifier); break;
            case u'↩': press(Qt::Key_Return, QStringLiteral("\r")); break;
            case u'⎋': press(Qt::Key_Escape, QStringLiteral("\x1b")); break;
            case u'↓': press(Qt::Key_Down); break;
            case u'↑': press(Qt::Key_Up); break;
            case u'→': press(Qt::Key_Right); break;
            case u'←': press(Qt::Key_Left); break;
            case u'⇓': press(Qt::Key_Down, {}, Qt::ShiftModifier); break;
            case u'⇑': press(Qt::Key_Up, {}, Qt::ShiftModifier); break;
            case u'⤓': press(Qt::Key_PageDown); break;
            case u'⤒': press(Qt::Key_PageUp); break;
            case u' ': press(Qt::Key_Space, x); break;
            default: press(x.isDigit() ? int(x.unicode()) : 0, x);
        }
    }
    QString chosen() const { return b.title(b.spot()); }
    QString onAir() const { return b.air() ? b.title(b.air()->spot) : QString(); }
    std::optional<ProElement> element(const QString &name) const { if (live.slide()) for (const auto &e : live.slide()->slide.elements()) if (e.name() == name) return e; return {}; }
    QString words(const QString &name) const { const auto e = element(name); return e ? plain::text(*e) : QString(); }
    /// Nothing when no slide is on air.
    QString onScreen() const { return live.slide() && !live.slide()->slide.elements().isEmpty() ? plain::text(live.slide()->slide.elements().first()) : QString(); }
    /// What the field with the keys shows.
    QString field() const { auto *i = w.activeFocusItem(); return i ? i->property("text").toString() : QString(); }
    QString text(Entry e) const { return b.fields->text(e); }
    void settle() { QTest::qWait(30); b.update(); }
    QStringList matches() const { QStringList l; if (b.fields->matches()) for (const auto &x : *b.fields->matches()) l.append(x.code); return l; }
    QStringList gathered() const { QStringList l; if (b.picks()) for (const auto &x : *b.picks()) l.append(b.title(x)); return l; }
};

/// A style made for songs: big letters with nothing that makes them smaller, and the place for the other language under the picture.
inline ProSlide songStyle(const QList<std::pair<QString, ProRect>> &boxes)
{
    ProSlide s(ProSize{1920, 1080});
    QList<ProElement> l;
    for (const auto &[n, f] : boxes) { auto e = DeckBuilder().element({n, QStringLiteral("Words"), f, 130}); e.setTextScaling(ProElement::Scaling::None); l.append(e); }
    s.setElements(l);
    return s;
}
inline QList<std::pair<QString, ProRect>> oneSeen() { return {{QStringLiteral("Original"), ProRect{30, 1190, 1850, 64}}, {QStringLiteral("Armenian"), ProRect{90, 0, 1735, 450}}}; }
/// The main screen gets that style.
inline QUuid dress(Desk &d)
{
    ProTheme::Slide one; one.setName(QStringLiteral("Songs")); one.setSlide(songStyle(oneSeen()));
    ProTheme theme; theme.slides = {one};
    d.s.write(QStringLiteral("Workspace/Themes/Songs/Theme"), theme.encoded());
    QUuid screen;
    for (const auto &x : d.ws.screens.items()) if (!x.isStage) { screen = x.id; break; }
    LookSpec look; look.name = QStringLiteral("Songs");
    LookSpec::Screen on; on.theme = ThemeReference{QStringLiteral("Songs"), d.ws.theme(QStringLiteral("Songs"))->slides.first().id()};
    look.screens.insert(screen, on);
    d.ws.looks.set({look});
    d.live.setLook(look.id);
    d.live.setSlideTransition({Transition::Kind::Cut, 0});
    return screen;
}
/// What one screen shows, in a small picture.
struct Screen {
    FrameRenderer frames{QSize(480, 270)};
    OutputView *view;
    Screen(const QUuid &id) : view(new OutputView(frames.root())) { view->setScreen(id); view->setSize({480, 270}); image(); }
    ~Screen() { delete view; }
    QImage image() { view->refresh(false); return frames.image(steadySeconds()); }
    /// The first and the last row with such a colour in it; -1 when there is none.
    template<class F> std::pair<int, int> rows(F want)
    {
        const QImage i = image();
        std::pair<int, int> r{-1, -1};
        for (int y = 0; y < i.height(); ++y) for (int x = 0; x < i.width(); x += 2) if (want(i.pixelColor(x, y))) { if (r.first < 0) r.first = y; r.second = y; break; }
        return r;
    }
};
inline bool isRed(const QColor &c) { return c.redF() > 0.6 && c.greenF() < 0.3; }
inline bool isGreen(const QColor &c) { return c.greenF() > 0.6 && c.redF() < 0.3; }
inline bool isLight(const QColor &c) { return c.valueF() > 0.6; }

} // namespace amvon::tests
