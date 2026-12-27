#pragma once
#include "Interchange/ProPresenter/Import.h"
#include "Songs.h"

namespace amvon::tests {
using namespace Qt::StringLiterals;
using Raw = WireMessage;
using Change = std::function<void(Raw &)>;

inline Raw raw(const Change &f) { Raw m; f(m); return m; }
inline Raw named(const QString &id, const QString &name, const Change &more = {}) { return raw([&](Raw &m) { m.setMessage(1, uuidMessage(id)); m.setString(2, name); if (more) more(m); }); }
inline Raw colour(double r, double g, double b) { return ProColor(r, g, b).raw(); }

/// A made-up ProPresenter workspace with a little of everything.
struct FakeWorkspace {
    const QString macro = u"11111111-1111-4111-8111-111111111111"_s, lost = u"22222222-2222-4222-8222-222222222222"_s, screen = u"33333333-3333-4333-8333-333333333333"_s, stage = u"44444444-4444-4444-8444-444444444444"_s;
    const QString look = u"55555555-5555-4555-8555-555555555555"_s, timer = u"66666666-6666-4666-8666-666666666666"_s, prop = u"88888888-8888-4888-8888-888888888888"_s, list = u"99999999-9999-4999-8999-999999999999"_s, layout = u"AAAAAAAA-AAAA-4AAA-8AAA-AAAAAAAAAAAA"_s, clear = u"BBBBBBBB-BBBB-4BBB-8BBB-BBBBBBBBBBBB"_s;
    propresenter::Source source;
    QString themeSlide, picture;
    /// `path` and `ending` stand around the addresses of files in the settings: those of a Mac or of Windows.
    explicit FakeWorkspace(const Scratch &s, const QString &themes = {}, const QString &song = u"file:///Users/somebody/Library/PP/Libraries/Songs/"_s) : picture(s.picture(u"pictures/lake.png"_s))
    {
        auto put = [&](const QString &path, const Raw &m) { s.write(u"PP/"_s + path, m.encoded()); };
        // Two songs; the second one calls a macro whose definition is gone.
        s.write(u"PP/Libraries/Songs/One.pro"_s, tests::song(u"One"_s, picture, macro).encoded());
        s.write(u"PP/Libraries/Songs/Two.pro"_s, tests::song(u"Two"_s, {}, lost).encoded());
        s.write(u"PP/Libraries/Songs/notes.txt"_s, "x"_ba);
        s.write(u"PP/Libraries/Other/Three.pro"_s, tests::song(u"Three"_s).encoded());
        // A theme with two slides and a picture of its own.
        const DeckBuilder b;
        const QString asset = s.picture(u"PP/Themes/Plain/Assets/paper.png"_s);
        QList<ProElement> second{b.picture(QUrl::fromLocalFile(asset), {64, 36})};
        for (const auto &x : b.boxes({{u"Original"_s, u"Text"_s}, {u"Armenian"_s, u"Text"_s}})) second.append(b.element(x));
        const QList<ProSlide> slides{*b.cue(b.boxes({{u"Original"_s, u"Text"_s}})).slide(), *b.cue(second, {}).slide()};
        themeSlide = slides[1].id();
        QList<Raw> all;
        for (qsizetype i = 0; i < slides.size(); ++i) { Raw w = slides[i].raw; w.setString(2, u"Slide %1"_s.arg(i + 1)); all.append(w); }
        put(u"Themes/Plain/Theme"_s, raw([&](Raw &m) { m.setMessages(3, all); }));
        const QString themeURL = themes.isEmpty() ? QUrl::fromLocalFile(s(u"PP/Themes/Plain/Theme"_s)).toString() : themes + u"Plain/Theme"_s;

        put(u"Configuration/Groups"_s, raw([&](Raw &m) { m.setMessages(1, {named(newProID(), u"Verse"_s, [](Raw &g) { g.setMessage(3, colour(1, 0, 0)); g.setMessage(4, raw([](Raw &k) { k.setInt(1, 22); })); }), named(newProID(), u"Припев"_s, [](Raw &g) { g.setMessage(3, colour(0, 1, 0)); })}); }));
        put(u"Configuration/Labels"_s, raw([&](Raw &m) { m.setMessages(1, {named(newProID(), u"Key change"_s, [](Raw &g) { g.setMessage(3, colour(0, 0, 1)); })}); }));
        auto counting = [](int kind, const Change &f, bool overrun = false) { return [=](Raw &t) { t.setMessage(10, raw([&](Raw &c) { c.setMessage(kind, raw(f)); if (overrun) c.setInt(4, 1); })); }; };
        put(u"Configuration/Timers"_s, raw([&](Raw &m) { m.setMessages(3, {named(timer, u"Break"_s, counting(1, [](Raw &c) { c.setReal(1, 300); }, true)), named(newProID(), u"Evening"_s, counting(2, [](Raw &c) { c.setReal(1, 7 * 3600); c.setInt(2, 1); })), named(newProID(), u"Strange"_s, [](Raw &t) { t.setMessage(10, raw([](Raw &c) { c.setInt(9, 1); })); })}); }));
        const auto canvas = b.cue({b.picture(QUrl::fromLocalFile(picture), {64, 36})}, {}).slide()->raw.message(1);
        put(u"Configuration/Props"_s, raw([&](Raw &m) { m.setMessages(2, {named(prop, u"Logo"_s, [&](Raw &p) { p.setMessages(10, {raw([&](Raw &a) { a.setInt(9, 6); a.setMessage(23, raw([&](Raw &x) { x.setMessage(3, raw([&](Raw &y) { y.setMessage(1, canvas); })); })); })}); })}); }));
        put(u"Configuration/ClearGroups"_s, raw([&](Raw &m) { m.setMessages(2, {named(clear, u"Words"_s, [](Raw &g) { g.setMessages(3, {raw([](Raw &t) { t.setInt(2, 5); }), raw([](Raw &t) { t.setInt(2, 7); })}); })}); }));
        auto action = [](int type, const Change &more = {}) { return raw([&](Raw &a) { a.setMessage(1, uuidMessage(newProID())); a.setInt(6, 1); a.setInt(9, type); if (more) more(a); }); };
        put(u"Configuration/Macros"_s, raw([&](Raw &m) {
            m.setMessages(2, {named(macro, u"Lights"_s, [&](Raw &x) {
                x.setMessage(3, colour(1, 1, 0));
                x.setMessages(4, {action(3, [&](Raw &a) { a.setMessage(25, raw([&](Raw &t) { t.setInt(2, 0); t.setMessage(4, named(timer, u"Break"_s)); })); }), action(5, [](Raw &a) { a.setMessage(26, raw([](Raw &c) { c.setInt(2, 2); })); }), action(18, [&](Raw &a) { a.setMessage(37, raw([&](Raw &l) { l.setMessage(1, named(look, u"Default"_s)); })); }), action(99)});
            })});
            m.setMessages(3, {named(newProID(), u"Service"_s, [&](Raw &c) { c.setMessages(3, {raw([&](Raw &i) { i.setMessage(1, uuidMessage(macro)); })}); })});
        }));
        put(u"Configuration/Stage"_s, raw([&](Raw &m) { m.setMessages(2, {named(layout, u"Singer"_s, [&](Raw &l) { l.setMessage(3, b.cue(b.boxes({{u"Words"_s, u"Current"_s}})).slide()->raw.message(1)); })}); }));
        auto display = [](const QString &id, const QString &name, int type) {
            return raw([&](Raw &m) {
                m.setString(1, name); m.setInt(2, type); m.setMessage(7, uuidMessage(id));
                m.setMessage(3, raw([](Raw &a) { a.setMessages(1, {raw([](Raw &o) { o.setString(2, u"Display"_s); o.setMessage(4, raw([](Raw &r) { r.setMessage(2, raw([](Raw &z) { z.setReal(1, 1280); z.setReal(2, 720); })); })); o.setMessage(14, raw([](Raw &d) { d.setString(1, u"Projector"_s); d.setInt(8, 1); })); })}); }));
            });
        };
        auto lookOf = [&](const QString &id, const QString &name, const QString &slide) {
            return named(id, name, [&](Raw &l) { l.setReal(5, 0.5); l.setMessages(3, {raw([&](Raw &x) { x.setMessage(1, uuidMessage(screen)); x.setInt(4, 1); x.setInt(7, 1); x.setMessage(5, raw([&](Raw &f) { f.setString(1, themeURL); f.setInt(3, 1); })); x.setMessage(6, uuidMessage(slide)); })}); });
        };
        put(u"Configuration/Workspace"_s, raw([&](Raw &m) {
            m.setMessages(1, {display(screen, u"Hall"_s, 1), display(stage, u"Stage"_s, 2)});
            m.setMessages(2, {lookOf(newProID(), u"Quiet"_s, slides[0].id()), lookOf(look, u"Default"_s, slides[0].id())});
            auto live = lookOf(u"CCCCCCCC-CCCC-4CCC-8CCC-CCCCCCCCCCCC"_s, u"Default"_s, themeSlide);
            live.setMessage(4, uuidMessage(look));
            m.setMessage(3, live);
            m.setMessages(6, {raw([&](Raw &x) { x.setMessage(1, named(stage, u"Stage"_s)); x.setMessage(2, named(layout, u"Singer"_s)); })});
        }));
        auto tree = [](const QList<Raw> &l) { return raw([&](Raw &m) { m.setMessage(3, raw([&](Raw &r) { r.setMessage(12, raw([&](Raw &c) { c.setMessages(1, l); })); })); }); };
        auto item = [](const QString &name, int field, const Change &f) { return named(newProID(), name, [&](Raw &i) { i.setMessage(field, raw(f)); }); };
        auto path = [](const QString &p) { return [=](Raw &m) { m.setMessage(1, raw([&](Raw &u) { u.setString(1, p); u.setInt(3, 1); })); }; };
        put(u"Playlists/Library"_s, tree({named(newProID(), u"Services"_s, [&](Raw &f) {
            f.setInt(3, 2);
            f.setMessage(12, raw([&](Raw &c) { c.setMessages(1, {named(list, u"Sunday"_s, [&](Raw &l) { l.setInt(3, 1); l.setMessage(13, raw([&](Raw &i) { i.setMessages(1, {item(u"Welcome"_s, 3, [](Raw &h) { h.setMessage(1, colour(0, 1, 1)); }), item(u"One"_s, 4, path(song + u"One.pro"_s)), item(u"Gone"_s, 4, path(song + u"Gone.pro"_s))}); })); })}); }));
        })}));
        ProAction media(ProAction::Media);
        media.setMedia(ProMedia(QUrl::fromLocalFile(picture), ProMedia::Content::Image, {64, 36}));
        put(u"Playlists/Media"_s, tree({named(newProID(), u"Loops"_s, [&](Raw &l) { l.setInt(3, 1); l.setMessage(13, raw([&](Raw &i) { i.setMessages(1, {item(u"Lake"_s, 5, [&](Raw &c) { c.setMessages(10, {media.raw}); })}); })); })}));
        source = propresenter::Source(s(u"PP"_s));
    }
    Report run(Place &c, const std::function<void(propresenter::Options &)> &change = {}) const
    {
        propresenter::Options o;
        if (change) change(o);
        return propresenter::import(source, source.inventory(), o, &c.c);
    }
};

} // namespace amvon::tests
