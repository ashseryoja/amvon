#include "Sample.h"
#include "Core/SlideActions.h"
#include "Core/Words.h"
#include "Render/LiveValues.h"
#include "Render/SlideRenderer.h"
#include "ShowUI/ClearList.h"
#include <QMimeData>
#include <QSignalSpy>

using namespace amvon;
using namespace amvon::tests;

/// Showing, selecting and changing slides.
class ShowModelTests : public QObject {
    Q_OBJECT
    std::unique_ptr<Place> place;
    ShowModel *m = nullptr;
    PresentationDocument *d = nullptr;
    QString id(const QString &w) const { return idOf(d->content(), w); }
    void rewrite(PresentationDocument *doc, const QString &old, const QString &words) const { doc->edit("Type", [&](ProPresentation &p) { order::change(p, {idOf(p, old)}, [&](ProCue &c) { auto s = *c.slide(); auto e = s.elements(); e[0].setRtf(rtf(words)); s.setElements(e); c.setSlide(s); }); }); }
    void newer(const QString &path) const { QFile f(path); QVERIFY(f.open(QIODevice::ReadWrite)); QVERIFY(f.setFileTime(QDateTime::currentDateTime().addSecs(5), QFileDevice::FileModificationTime)); }
private slots:
    void init()
    {
        place = std::make_unique<Place>();
        m = place->model.get();
        place->ws.groupColors.set({kind("Verse", ProColor::white(), "V"), kind("Chorus", ProColor::white(), "C")});
        d = place->open(brief("S", "Verse:a,b Chorus:c,d Verse:e"));
        QVERIFY(d);
    }
    void cleanup() { place.reset(); }

    void clicksShowAndSelect()
    {
        QCOMPARE(m->slides->count(), 5);
        m->clickRow(1, 0, 1);
        QCOMPARE(place->onAir(), QStringLiteral("b"));
        QCOMPARE(m->selection->ids(), Cues{m->slides->idAt(1)});
        settle();
        QCOMPARE(m->air->liveID(), m->slides->idAt(1));
        QCOMPARE(place->context.documents()->selectedCues(), QSet<QString>{id("b")});
        m->clickRow(3, Qt::ShiftModifier, 1);
        QCOMPARE(m->selection->count(), 3);
        QCOMPARE(place->onAir(), QStringLiteral("b"));
        m->clickRow(2, Qt::ControlModifier, 1);
        QCOMPARE(m->selection->targets(), (Cues{id("b"), id("d")}));
        m->options->setClickShows(false);
        m->clickRow(0, 0, 1);
        QCOMPARE(place->onAir(), QStringLiteral("b"));
        m->clickRow(0, 0, 2);
        QCOMPARE(place->onAir(), QStringLiteral("a"));
    }
    void aFrameSelectsWhatItTouches()
    {
        // Three in a row, 100 wide with a gap of 10, 60 high in lines of 80.
        const auto draw = [&](const QRectF &r, bool adding = false) { m->selection->beginFrame(); m->selection->frame(r, 3, {110, 80}, {100, 60}, adding); return m->selection->count(); };
        QCOMPARE(draw({10, 10, 120, 10}), 2);
        QCOMPARE(draw({101, 0, 8, 200}), 0);
        QCOMPARE(draw({10, 10, 500, 500}), 5);
        QCOMPARE(draw({230, 30, -90, 60}), 3); // drawn to the left: b, c and e
        QCOMPARE(draw({0, 0, 5, 5}, true), 4);
        QCOMPARE(m->selection->targets(), (Cues{id("a"), id("b"), id("c"), id("e")}));
    }
    void spaceAndArrowsWalkAndSkipDisabled()
    {
        m->changes->setEnabled(false, {id("b")});
        m->rebuild();
        m->step(1);
        QCOMPARE(place->onAir(), QStringLiteral("a"));
        m->step(1);
        QCOMPARE(place->onAir(), QStringLiteral("c"));
        m->step(-1);
        QCOMPARE(place->onAir(), QStringLiteral("a"));
        m->show(place->at("e"));
        m->step(1);
        QCOMPARE(place->onAir(), QStringLiteral("e"));
        QVERIFY(!m->show(place->at("b")));
        QCOMPARE(place->onAir(), QStringLiteral("e"));
    }
    void aNewlyOpenedPresentationStartsFromTheSelectedSlide()
    {
        m->step(1);
        QCOMPARE(place->onAir(), QStringLiteral("a"));
        place->open(brief("T", "Verse:x,y,z"));
        QCOMPARE(m->air->liveID(), QString());
        settle();
        QVERIFY(files::same(m->air->elsewhere(), d->path()));
        QCOMPARE(m->air->elsewhereName(), QStringLiteral("S"));
        m->step(-1); // back does not jump into the new one
        QCOMPARE(place->onAir(), QStringLiteral("a"));
        m->selection->select(m->slides->idAt(1));
        m->step(1);
        QCOMPARE(place->onAir(), QStringLiteral("y"));
        m->step(1);
        QCOMPARE(place->onAir(), QStringLiteral("z"));
        place->context.documents()->setCurrent(d);
        settle();
        m->air->goThere();
        QCOMPARE(m->title(), QStringLiteral("T"));
    }
    void groupKeysGoThroughRepeats()
    {
        QVERIFY(m->press("C"));
        QCOMPARE(place->onAir(), QStringLiteral("c"));
        settle();
        QVERIFY(m->press("V"));
        QCOMPARE(place->onAir(), QStringLiteral("e"));
        settle();
        QVERIFY(m->press("V"));
        QCOMPARE(place->onAir(), QStringLiteral("a"));
        QVERIFY(!m->press("Z"));
        m->changes->setHotKey(ProKey::code("V"), {id("d")});
        m->rebuild();
        QVERIFY(m->press("V"));
        QCOMPARE(place->onAir(), QStringLiteral("d"));
        // The badge shows the key that works, also when it comes from the workspace, and follows the settings.
        QCOMPARE(m->slides->list()[2].group.key, QStringLiteral("C"));
        place->ws.groupColors.edit([](auto &l) { l[1].key = QStringLiteral("R"); });
        settle();
        QCOMPARE(m->slides->list()[2].group.key, QStringLiteral("R"));
        QVERIFY(m->press("R"));
        QVERIFY(!m->press("C"));
    }
    void thumbnailsFollowTheLook()
    {
        // Slides are shown as they are in the file until the operator asks for the theme of the Look.
        QVERIFY(!m->looks->theme() && !m->options->usesTheme());
        // A theme with one narrow strip for the words, so that long words do not fit any more.
        ProSlide s(ProSize{1920, 1080});
        s.setElements({ProElement("Words", {100, 900, 400, 60}, rtf("Words", 60))});
        ProTheme t;
        ProTheme::Slide part(s.raw);
        part.setName("Strip");
        t.slides = {part};
        const QString folder = place->folder.path() + QStringLiteral("/Themes/Narrow");
        QVERIFY(QDir().mkpath(folder));
        { QFile f(folder + QStringLiteral("/Theme")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(t.encoded()); }
        rewrite(d, "a", "Many words that will never fit into one narrow strip");
        m->rebuild();
        const auto overflows = [&] { const auto f = m->slides->facts(m->slides->list()[0]); return f ? int(f->overflows) : -1; };
        QTRY_COMPARE(overflows(), 0);
        place->ws.looks.edit([&](auto &l) { l[0].screens[*m->options->previewScreen()].theme = ThemeReference{QStringLiteral("Narrow"), t.slides[0].id()}; });
        place->live.setLook(place->ws.looks.items()[0].id);
        settle();
        QVERIFY(!m->looks->theme());
        m->options->setUsesTheme(true);
        QTRY_VERIFY(m->looks->theme());
        QTRY_COMPARE(overflows(), 1);
        m->options->setUsesTheme(false);
        QVERIFY(!m->looks->theme());
        QTRY_COMPARE(overflows(), 0);
    }
    /// Earlier versions wrote this option on every quit, chosen or not.
    void oldThemeOptionIsNotRead()
    {
        ShowOptions old;
        QVERIFY(json::read(QJsonObject{{"usesTheme", true}, {"size", 300}}, old));
        QVERIFY(!old.usesTheme);
        QCOMPARE(old.size, 300.0);
        ShowOptions o, back;
        o.usesTheme = true;
        QVERIFY(json::read(json::write(o), back) && back.usesTheme);
    }
    void numbersAndKeysOfTheKeyboard()
    {
        ShowKeys keys(m);
        QVERIFY(keys.press(21));
        QCOMPARE(m->typed(), QStringLiteral("4"));
        QVERIFY(keys.press(36));
        QCOMPARE(place->onAir(), QStringLiteral("d"));
        QCOMPARE(m->typed(), QString());
        QVERIFY(keys.press(18) && keys.press(51)); // 1, Backspace
        QCOMPARE(m->typed(), QString());
        QVERIFY(keys.press(23) && keys.press(53)); // 5, Escape
        QCOMPARE(m->typed(), QString());
        QCOMPARE(place->onAir(), QStringLiteral("d"));
        QVERIFY(keys.press(8)); // C by position, whatever the layout
        QCOMPARE(place->onAir(), QStringLiteral("c"));
        QVERIFY(keys.press(49));
        QCOMPARE(place->onAir(), QStringLiteral("d"));
        QVERIFY(keys.press(123));
        QCOMPARE(place->onAir(), QStringLiteral("c"));
        QVERIFY(keys.press(115));
        QCOMPARE(place->onAir(), QStringLiteral("a"));
        QVERIFY(keys.press(121)); // Page Down, as remote controls for presenters send it
        QCOMPARE(place->onAir(), QStringLiteral("b"));
        QVERIFY(!keys.press(9, true));
        QVERIFY(!keys.press(96));
        m->changes->setHotKey(ProKey::code("5"), {id("b")});
        m->rebuild();
        m->show(place->at("e"));
        QVERIFY(keys.press(23));
        QCOMPARE(place->onAir(), QStringLiteral("b"));
        m->selection->set({});
        QVERIFY(!keys.press(51));
        QCOMPARE(d->content().cues.size(), 5);
    }
    void announcementsLeaveTheMainSlideAlone()
    {
        m->show(place->at("a"));
        m->show(place->at("c"), true);
        QCOMPARE(place->onAir(), QStringLiteral("a"));
        QCOMPARE(place->live.announcement()->cueID, id("c"));
        settle();
        QCOMPARE(m->air->announcedID(), place->at("c").id);
        QCOMPARE(m->air->liveID(), place->at("a").id);
    }
    void aPresentationCanBeAnAnnouncement()
    {
        auto *docs = place->context.documents();
        auto &lib = place->lib();
        auto *news = place->open(brief("News", "Intro:n,m Verse:o,p"));
        docs->setCurrent(d);
        m->show(place->at("b"));
        docs->setCurrent(news);
        QVERIFY(!m->slides->announces());
        lib.setAnnouncement(true, {news->path()});
        QVERIFY(m->slides->announces() && lib.isAnnouncement(news->path()) && !lib.isAnnouncement(d->path()));
        QCOMPARE(place->onAir(), QStringLiteral("b"));
        // Space, keys and clicks work on the announcements; the song stays below.
        m->step(1);
        QCOMPARE(place->announced(), QStringLiteral("n"));
        m->step(1);
        QCOMPARE(place->announced(), QStringLiteral("m"));
        settle();
        QCOMPARE(m->air->announcedID(), m->slides->idAt(1));
        QCOMPARE(m->air->liveID(), QString());
        QCOMPARE(m->air->currentID(), m->slides->idAt(1));
        QVERIFY(m->press("V"));
        QCOMPARE(place->announced(), QStringLiteral("o"));
        m->clickRow(3, 0, 1);
        QCOMPARE(place->announced(), QStringLiteral("p"));
        m->step(1);
        QCOMPARE(place->announced(), QStringLiteral("p"));
        m->step(-1);
        QCOMPARE(place->announced(), QStringLiteral("o"));
        QCOMPARE(place->onAir(), QStringLiteral("b"));
        const auto first = m->slides->list()[0];
        m->show(first, false);
        QCOMPARE(place->onAir(), QStringLiteral("n"));
        QCOMPARE(place->announced(), QStringLiteral("o"));
        // Back at the song, Space goes on there.
        docs->setCurrent(d);
        m->show(place->at("b"));
        settle();
        QVERIFY(files::same(m->air->announcedPath(), news->path()));
        m->step(1);
        QCOMPARE(place->onAir(), QStringLiteral("c"));
        QCOMPARE(place->announced(), QStringLiteral("o"));
        // Undo works as for every other change, and the lists follow.
        docs->setCurrent(news);
        news->undo();
        settle();
        QVERIFY(!m->slides->announces() && !lib.isAnnouncement(news->path()));
    }
    void severalFilesBecomeAnnouncementsAtOnce()
    {
        auto &lib = place->lib();
        const QStringList others{place->open(brief("X", "Verse:x"))->path(), place->open(brief("Y", "Verse:x"))->path()};
        place->context.documents()->setCurrent(d);
        lib.setAnnouncement(true, others);
        for (const auto &o : others) QVERIFY(load(o).isAnnouncement() && lib.isAnnouncement(o));
        QVERIFY(!m->slides->announces());
        lib.setAnnouncement(false, {others[0]});
        QVERIFY(!load(others[0]).isAnnouncement() && load(others[1]).isAnnouncement() && !lib.isAnnouncement(others[0]));
        // A file that arrives as an announcement is marked without being opened.
        auto p = brief("Z", "Verse:z");
        p.setAnnouncement(true);
        const QString z = place->main() + QStringLiteral("/Z.pro");
        QVERIFY(save(p, z));
        lib.refresh();
        QTRY_VERIFY(lib.isAnnouncement(z));
        QVERIFY(lib.isAnnouncement(others[1]));
        QVERIFY(!place->context.documents()->opened(z));
    }
    void editingAnAnnouncementOnAirFollows()
    {
        place->lib().setAnnouncement(true, {d->path()});
        m->show(place->at("c"));
        settle();
        m->order->duplicate({id("a")});
        settle();
        QCOMPARE(place->live.announcement()->index, 3);
        QCOMPARE(place->live.announcement()->total, 6);
        rewrite(d, "c", "new");
        settle();
        QCOMPARE(place->announced(), QStringLiteral("new"));
        QVERIFY(!place->live.slide());
    }
    void thePictureOfASlideLiesBehindItsWords()
    {
        m->media->attach({*mediafiles::item(picture(place->folder.path() + QStringLiteral("/p.png")))}, place->at("a").id);
        const auto &all = d->content().cues;
        const SlideInfo info(*std::find_if(all.begin(), all.end(), [&](const ProCue &q) { return q.id() == id("a"); }));
        const auto find = [this](const ProMedia &media) { return place->context.resolve(media); };
        const auto corner = [&](bool shown) {
            const auto f = slidework::facts(info, {}, shown, find);
            return SlideRenderer().draw(f.picture.value_or(*info.slide), QSize(320, 180)).pixelColor(3, 3);
        };
        QVERIFY(corner(true).alpha() == 255 && corner(true).lightness() > 0);
        QVERIFY(corner(false).alpha() == 0);
    }
    void sizeAndEndOfMediaOnSlides()
    {
        const QString file = picture(place->folder.path() + QStringLiteral("/p.png"));
        const auto item = [&] { return *mediafiles::item(file); };
        m->media->attach({item(), item()}, place->at("a").id);
        m->media->attach({MediaItem("v", "/nowhere/v.mov", MediaItem::Kind::Video)}, place->at("c").id);
        m->rebuild();
        const auto both = m->media->of({id("a"), id("c")});
        QCOMPARE(both.size(), 2);
        QVERIFY(both[0].kind == MediaItem::Kind::Image && both[1].kind == MediaItem::Kind::Video);
        QVERIFY(m->media->of({id("d")}).isEmpty());
        m->show(place->at("a"));
        QVERIFY(place->live.media()->item.scaling == MediaScaling::Fill);
        const auto stamp = place->live.media()->stamp;
        m->media->change(MediaItem::Kind::Image, {id("a"), id("b")}, [](MediaItem &i) { i.scaling = MediaScaling::Stretch; });
        m->rebuild();
        QVERIFY(m->media->of({id("a")})[0].scaling == MediaScaling::Stretch && m->media->of({id("b")})[0].scaling == MediaScaling::Stretch);
        QVERIFY(place->live.media()->item.scaling == MediaScaling::Stretch);
        QCOMPARE(place->live.media()->stamp, stamp);
        QVERIFY(d->canUndo());
        m->media->change(MediaItem::Kind::Video, {id("c")}, [](MediaItem &i) { apply(MediaEnd::Hold, i); });
        m->rebuild();
        QVERIFY(mediaEnd(m->media->of({id("c")})[0]) == MediaEnd::Hold);
        // A file of the bin has one setting everywhere.
        MediaPlaylist bin;
        bin.name = "Bin";
        bin.items = {item()};
        place->ws.media.set({bin});
        const auto before = d->content().encoded();
        m->media->change(MediaItem::Kind::Image, {id("a")}, [](MediaItem &i) { i.scaling = MediaScaling::Fit; });
        m->rebuild();
        QVERIFY(place->ws.media.items()[0].items[0].scaling == MediaScaling::Fit);
        QVERIFY(m->media->binItem(file)->scaling == MediaScaling::Fit);
        QVERIFY(m->media->of({id("b")})[0].scaling == MediaScaling::Fit);
        // Both came with one choice, so both go with one step.
        auto *undo = place->context.undo();
        const auto both2 = [&] { m->rebuild(); return m->media->of({id("a")})[0].scaling == MediaScaling::Fit && place->ws.media.items()[0].items[0].scaling == MediaScaling::Fit; };
        QVERIFY(both2());
        undo->undo(d);
        m->rebuild();
        QVERIFY(place->ws.media.items()[0].items[0].scaling == MediaScaling::Fill);
        QCOMPARE(d->content().encoded(), before);
        QVERIFY(undo->canRedo(d));
        undo->redo(d);
        QVERIFY(both2());
    }
    /// With nothing but the slide on air chosen, the choice goes along. Anything else the operator chose stays.
    void theChoiceFollowsTheShow()
    {
        m->clickRow(0, 0, 1);
        settle();
        const auto next = [&] { place->context.commands()->run(Command::nextSlide()); settle(); };
        next();
        QCOMPARE(m->selection->ids(), Cues{m->slides->idAt(1)});
        // From there a click with Shift reaches.
        m->clickRow(3, Qt::ShiftModifier, 1);
        QCOMPARE(m->selection->count(), 3);
        next();
        QCOMPARE(m->selection->count(), 3);
        m->options->setClickShows(false);
        m->clickRow(4, 0, 1);
        next();
        QCOMPARE(place->onAir(), QStringLiteral("d"));
        QCOMPARE(m->selection->ids(), Cues{m->slides->idAt(4)});
        m->selection->set({});
        next();
        QVERIFY(m->selection->ids().isEmpty());
    }
    /// The slide worked on in the editor is the chosen one when the operator comes back.
    void theSlideOfTheEditorIsChosen()
    {
        m->clickRow(0, 0, 1);
        settle();
        QSignalSpy seen(m, &ShowModel::reveal);
        place->context.documents()->setSelectedCues({id("d")});
        QCOMPARE(m->selection->ids(), Cues{m->slides->idAt(3)});
        QVERIFY(!seen.isEmpty());
        // What is not in this presentation changes nothing.
        place->context.documents()->setSelectedCues({QStringLiteral("somewhere else")});
        QCOMPARE(m->selection->ids(), Cues{m->slides->idAt(3)});
    }
    void aNewSlideHasAnEmptyBox()
    {
        m->selection->select(place->at("c").id);
        m->order->addSlide();
        m->rebuild();
        const auto now = *d->content().cue(*m->selection->targets().constBegin());
        const auto beside = *d->content().cue(id("c"));
        const auto a = now.slide()->elements(), b = beside.slide()->elements();
        QCOMPARE(a.size(), 1);
        QCOMPARE(RichText::plain(a[0]), QString());
        QCOMPARE(a[0].frame(), b[0].frame());
        QVERIFY(a[0].id() != b[0].id());
        QVERIFY(now.slide()->id() != beside.slide()->id());
        // One can type there at once: the words get the look of the slide beside it.
        QVERIFY(m->slides->list()[3].info->slide.has_value());
    }
    void filesThatCameBackAreNoLongerMissing()
    {
        const QString file = place->folder.path() + QStringLiteral("/later.png");
        m->media->attach({MediaItem("later", file, MediaItem::Kind::Image)}, place->at("a").id);
        m->rebuild();
        const auto lost = [&] { const auto e = place->at("a"); const auto f = m->slides->facts(e); return f ? int(f->missing.size()) : -1; };
        QTRY_COMPARE(lost(), 1);
        picture(file);
        m->looks->lookAtFiles();
        QTRY_COMPARE(lost(), 0);
        QVERIFY(QFile::remove(file));
        m->looks->lookAtFiles();
        QTRY_COMPARE(lost(), 1);
    }
    void repeatedGroupsAreSeparatePlaces()
    {
        const auto g = groupIDs(d->content());
        m->arrangements->add("A");
        m->arrangements->edit("Change", [&](QStringList &l) { l = QStringList{g[1], g[0], g[1]}; });
        m->rebuild();
        QCOMPARE(place->shown(), QStringLiteral("c,d,a,b,c,d"));
        const auto e = m->slides->list()[4];
        m->show(e);
        settle();
        QCOMPARE(m->air->liveID(), m->slides->idAt(4));
        QCOMPARE(place->live.slide()->index, 4);
        m->step(1);
        QCOMPARE(place->live.slide()->index, 5);
        QCOMPARE(m->selection->targets(m->slides->idAt(4)), Cues{id("c")});
        m->arrangements->removeGroup(0);
        m->rebuild();
        QCOMPARE(place->shown(), QStringLiteral("a,b,c,d"));
        settle();
        QCOMPARE(place->live.slide()->index, 3);
        m->arrangements->remove();
        m->rebuild();
        QCOMPARE(m->slides->count(), 5);
        QVERIFY(d->content().arrangements.isEmpty());
    }
    void theChipsOfAnArrangement()
    {
        m->arrangements->add("A");
        m->rebuild();
        const auto names = [&] { QStringList l; for (const auto &c : m->arrangements->orderChips()) l.append(c.toMap()["name"].toString()); return l.join(u' '); };
        QCOMPARE(names(), QStringLiteral("Verse Chorus Verse"));
        m->arrangements->repeatChip(1);
        m->rebuild();
        QCOMPARE(names(), QStringLiteral("Verse Chorus Chorus Verse"));
        m->arrangements->moveChip(0, 3);
        m->rebuild();
        QCOMPARE(names(), QStringLiteral("Chorus Chorus Verse Verse"));
        m->arrangements->removeChip(0);
        m->arrangements->addChip(1);
        m->rebuild();
        QCOMPARE(names(), QStringLiteral("Chorus Verse Verse Chorus"));
        m->show(place->at("a"));
        settle();
        QStringList playing;
        for (const auto &c : m->arrangements->orderChips()) playing.append(c.toMap()["playing"].toBool() ? "x" : "-");
        QCOMPARE(playing.join(QString()).count(u'x'), 1);
    }
    void editingWhatIsOnAirFollows()
    {
        m->show(place->at("c"));
        settle();
        const auto stamp = place->live.slide()->stamp;
        m->order->duplicate({id("a")});
        settle();
        QCOMPARE(place->live.slide()->index, 3);
        QCOMPARE(place->live.slide()->total, 6);
        QCOMPARE(place->live.slide()->stamp, stamp);
        const auto old = d->content();
        rewrite(d, "c", "new words");
        settle();
        QCOMPARE(place->onAir(), QStringLiteral("new words"));
        QVERIFY(place->live.slide()->stamp != stamp);
        QVERIFY(transition(place->live.slide()->slide)->kind == Transition::Kind::Cut);
        d->edit("Back", [&](ProPresentation &p) { p = old; });
        settle();
        QCOMPARE(place->onAir(), QStringLiteral("c"));
        m->options->setUpdatesLive(false);
        rewrite(d, "c", "later");
        settle();
        QCOMPARE(place->onAir(), QStringLiteral("c"));
        m->options->setUpdatesLive(true);
        m->order->remove({id("later")});
        settle();
        QCOMPARE(place->onAir(), QStringLiteral("c")); // deleting does not black out the screen
    }
    void editsUndoAsOneStep()
    {
        const auto before = d->content();
        m->order->remove({id("a"), id("d")});
        QCOMPARE(outline(d->content()), QStringLiteral("Verse:b Chorus:c Verse:e"));
        QCOMPARE(m->selection->count(), 1);
        d->undo();
        QVERIFY(d->content() == before);
        d->redo();
        QCOMPARE(d->content().cues.size(), 3);
    }
    void dropsMoveSlidesAndGroups()
    {
        using M = SlideList::Mark;
        QStringList e;
        for (int i = 0; i < 5; ++i) e.append(m->slides->idAt(i));
        const auto back = [&] { d->undo(); m->rebuild(); };
        m->order->drop({e[0]}, {M::After, e[2]}, false);
        QCOMPARE(outline(d->content()), QStringLiteral("Verse:b Chorus:c,a,d Verse:e"));
        QCOMPARE(m->selection->count(), 1);
        back();
        m->order->drop({e[2], e[3]}, {M::Before, e[0]}, false);
        QCOMPARE(outline(d->content()), QStringLiteral("Chorus:c,d Verse:a,b Verse:e"));
        back();
        m->order->drop({e[0]}, {M::Before, e[4]}, true);
        QCOMPARE(outline(d->content()), QStringLiteral("Verse:a,b Chorus:c,d Verse:a,e"));
        back();
        m->order->drop({e[0], e[1]}, {M::Before, e[1]}, false);
        QCOMPARE(outline(d->content()), QStringLiteral("Verse:a,b Chorus:c,d Verse:e"));
    }
    void wholeGroupsMoveInsideAnArrangement()
    {
        const auto g = groupIDs(d->content());
        m->arrangements->add("A");
        m->arrangements->edit("x", [&](QStringList &l) { l = QStringList{g[0], "gone", g[1], g[2]}; });
        m->rebuild();
        m->order->drop({m->slides->idAt(4)}, {SlideList::Mark::Before, m->slides->idAt(0)}, false);
        m->rebuild();
        QCOMPARE(place->shown(), QStringLiteral("e,a,b,c,d"));
        QCOMPARE(groupIDs(d->content()), g); // the file's own order stays
    }
    void addCutPasteAndGroup()
    {
        m->selection->select(place->at("c").id);
        m->order->addSlide();
        m->rebuild();
        QCOMPARE(d->content().groups[1].cueIDs().size(), 3);
        QCOMPARE(m->selection->targets(), Cues{d->content().groups[1].cueIDs()[1]});
        m->order->remove(m->selection->targets());
        m->rebuild();
        m->selection->select(place->at("a").id);
        m->order->cut(m->selection->targets());
        m->rebuild();
        QCOMPARE(outline(d->content()), QStringLiteral("Verse:b Chorus:c,d Verse:e"));
        QVERIFY(m->order->canPaste());
        m->order->paste(place->at("d").id);
        m->rebuild();
        QCOMPARE(outline(d->content()), QStringLiteral("Verse:b Chorus:c,d,a Verse:e"));
        m->selection->selectGroup(place->at("c"));
        QCOMPARE(m->selection->count(), 3);
        m->changes->assign(m->selection->targets(), kind("Tag"));
        QCOMPARE(outline(d->content()), QStringLiteral("Verse:b Tag:c,d,a Verse:e"));
        m->order->pasteAtEnd();
        QCOMPARE(outline(d->content()), QStringLiteral("Verse:b Tag:c,d,a Verse:e,a"));
    }
    /// The way a song without groups gets them: from the top down.
    void aGroupReachesToTheEnd()
    {
        const auto green = kind("Verse 2", ProColor(0.1, 0.7, 0.3)), red = kind("Chorus 2", ProColor(0.8, 0.1, 0.2));
        const auto from = [&](const QString &w, const NamedColor &k) { m->changes->assignFrom(place->at(w).id, k); m->rebuild(); return outline(d->content()); };
        QCOMPARE(from("b", green), QStringLiteral("Verse:a Verse 2:b,c,d,e"));
        for (int i = 1; i < 5; ++i) QVERIFY(order::isNear(*m->slides->list()[i].group.color, green.color));
        // One slide stays selected, so the next one further down is a new beginning and not part of a selection.
        QCOMPARE(m->selection->targets(), Cues{id("b")});
        QCOMPARE(m->selection->targets(place->at("d").id), Cues{id("d")});
        QCOMPARE(from("d", red), QStringLiteral("Verse:a Verse 2:b,c Chorus 2:d,e"));
        QCOMPARE(from("e", green), QStringLiteral("Verse:a Verse 2:b,c Chorus 2:d Verse 2:e"));
        QCOMPARE(from("a", red), QStringLiteral("Chorus 2:a,b,c,d,e"));
        QCOMPARE(d->content().cues.size(), 5);
        // Only the slides that were chosen, when there are several, or the one that was asked for.
        m->changes->assign({id("c")}, green);
        QCOMPARE(outline(d->content()), QStringLiteral("Chorus 2:a,b Verse 2:c Chorus 2:d,e"));
        d->undo();
        QCOMPARE(outline(d->content()), QStringLiteral("Chorus 2:a,b,c,d,e")); // one step back
    }
    /// Groups behind the slide may play before it as well, so an arrangement keeps its order.
    void inAnArrangementAGroupEndsWithItsGroup()
    {
        const auto g = groupIDs(d->content());
        m->arrangements->add("A");
        m->arrangements->edit("x", [&](QStringList &l) { l = QStringList{g[0], g[1], g[0], g[2]}; });
        m->rebuild();
        const QString before = place->shown();
        m->changes->assignFrom(place->at("d").id, kind("Tag"));
        m->rebuild();
        QCOMPARE(outline(d->content()), QStringLiteral("Verse:a,b Chorus:c Tag:d Verse:e"));
        QCOMPARE(place->shown(), before);
    }
    void mediaGoesToFollowingSlidesAndReplacesTheOldBackground()
    {
        QStringList paths;
        QList<MediaItem> items;
        for (int i = 1; i <= 3; ++i) { paths.append(picture(QStringLiteral("%1/%2.png").arg(place->folder.path()).arg(i))); items.append(*mediafiles::item(paths.last())); }
        QCOMPARE(mediafiles::size(items[0])->width, 1600.0);
        QVERIFY(!mediafiles::item("/a/b.txt"));
        QVERIFY(m->media->attach(items.mid(0, 2), place->at("b").id));
        const auto counts = [&] { QStringList l; for (const auto &c : d->content().cues) l.append(QString::number(c.actions().size())); return l.join(QString()); };
        QCOMPARE(counts(), QStringLiteral("12211"));
        m->rebuild();
        m->media->attach({items[2]}, place->at("b").id);
        QCOMPARE(counts(), QStringLiteral("12211"));
        place->context.commands()->show(d->content().cues[1].id(), d);
        QVERIFY(files::same(place->live.media()->item.path, paths[2]));
    }
    void actionsOfASlide()
    {
        const Cues a{id("a")};
        const auto kinds = [&] { return int(d->content().cue(id("a"))->actions().size()); };
        m->changes->add(Command::look(place->ws.looks.items()[0].id), a);
        m->changes->add(Command::look(place->ws.looks.items()[0].id), a);
        QCOMPARE(kinds(), 2); // one look replaces the other
        m->changes->add(Command::clear(OutputLayer::Props), a);
        m->changes->add(Command::clearAll(), a);
        m->rebuild();
        QCOMPARE(m->slides->list()[0].info->badges.size(), 3);
        const auto b = m->slides->list()[0].info->badges[0];
        m->changes->toggleAction(b.id, id("a"));
        m->rebuild();
        QVERIFY(!m->slides->list()[0].info->badges[0].isEnabled);
        m->changes->removeAction(b.id, id("a"));
        QCOMPARE(kinds(), 3);
        m->changes->removeActions(a);
        QCOMPARE(kinds(), 1);
        m->changes->setLabel(ProLabel{"Quiet", ProColor(0, 0, 1)}, a);
        m->changes->setTransition(Transition{Transition::Kind::Zoom, 1.5}, a);
        m->rebuild();
        QCOMPARE(m->slides->list()[0].info->label->text, QStringLiteral("Quiet"));
        QCOMPARE(m->slides->list()[0].info->transition->duration, 1.5);
        QCOMPARE(reread(d->content()).cue(id("a"))->label()->text, QStringLiteral("Quiet"));
    }
    void outsideChangesAndTroubleAreHandled()
    {
        m->changes->setEnabled(false, {id("a")});
        QVERIFY(d->hasUnsavedChanges());
        auto other = d->content();
        other.setName("Changed elsewhere");
        QVERIFY(save(other, d->path()));
        newer(d->path());
        d->save();
        settle();
        QVERIFY(!m->problem().isEmpty() && d->hasUnsavedChanges());
        m->saveCopy();
        settle();
        auto *copy = place->context.documents()->current();
        QVERIFY(copy && copy != d);
        QCOMPARE(QFileInfo(copy->path()).fileName(), QStringLiteral("S copy.pro"));
        QVERIFY(!copy->content().cues[0].isEnabled());
        QCOMPARE(copy->content().name(), QStringLiteral("S copy"));
        QVERIFY(copy->content().id() != d->content().id());
        QCOMPARE(d->content().name(), QStringLiteral("Changed elsewhere"));
        QVERIFY(d->error().isEmpty() && m->problem().isEmpty());
        QCOMPARE(load(d->path()).name(), QStringLiteral("Changed elsewhere"));
    }
    void reloadTakesTheVersionOnDisk()
    {
        m->changes->setEnabled(false, {id("a")});
        auto other = d->content();
        other.setName("Theirs");
        other.cues[0].setEnabled(true);
        QVERIFY(save(other, d->path()));
        newer(d->path());
        d->save();
        QVERIFY(!d->error().isEmpty());
        m->reloadFromDisk();
        settle();
        QVERIFY(m->problem().isEmpty());
        QCOMPARE(d->content().name(), QStringLiteral("Theirs"));
        QVERIFY(m->slides->list()[0].info->isEnabled);
    }
    /// Verses copied on the Bible page.
    void versesStandBehindTheChosenSlide()
    {
        auto cues = brief("x", "x:one,two").cues;
        for (auto &c : cues) { c.setScripture(true); c.setLabel(ProLabel{"John 3:16", {}}); }
        desk::copy(SlideClip::of(cues, "John 3")->mimeData(QStringLiteral("words")));
        QCOMPARE(desk::copied()->text(), QStringLiteral("words"));
        m->selection->select(m->slides->idAt(0));
        m->order->paste();
        m->rebuild();
        QCOMPARE(outline(d->content()), QStringLiteral("Verse:a,one,two,b Chorus:c,d Verse:e"));
        QCOMPARE(m->selection->count(), 2);
        QCOMPARE(d->undoName(), QStringLiteral("Paste slides"));
        // They are fitted into the look of verses, the words of the song are not.
        QVERIFY(!m->slides->list()[0].info->fits && m->slides->list()[1].info->fits && m->slides->list()[2].info->fits && !m->slides->list()[3].info->fits);
        m->show(place->at("a"));
        QVERIFY(!place->live.slide()->fits && place->live.slide()->nextFits);
        m->step(1);
        QVERIFY(place->live.slide()->fits && place->live.slide()->nextFits);
        // Copied again they stay verses.
        m->selection->select(m->slides->idAt(1));
        m->order->copy(m->selection->targets());
        QVERIFY(SlideClip::read(desk::copied())->cues()[0].isScripture());
        // Their look in the grid is the one of verses, when slides are drawn in the look of the screen.
        auto look = *d->content().cues[0].slide();
        place->live.setScriptureLook(look);
        m->options->setUsesTheme(false);
        m->looks->refresh();
        QVERIFY(!m->looks->lookOf(*m->slides->list()[1].info));
        m->options->setUsesTheme(true);
        m->looks->refresh();
        QTRY_VERIFY(m->looks->lookOf(*m->slides->list()[1].info));
        QVERIFY(m->looks->lookOf(*m->slides->list()[1].info)->isScripture);
        d->undo();
        QCOMPARE(outline(d->content()), QStringLiteral("Verse:a,b Chorus:c,d Verse:e"));
    }
    /// What the pages see of a change: only the rows it concerns.
    void onlyTheRowsThatChangedAreDrawnAgain()
    {
        settle(30);
        QTRY_VERIFY(!m->looks->isBusy());
        settle();
        QSet<int> rows;
        int resets = 0;
        connect(m->slides, &QAbstractItemModel::dataChanged, this, [&](const QModelIndex &a, const QModelIndex &b) { for (int i = a.row(); i <= b.row(); ++i) rows.insert(i); });
        connect(m->slides, &QAbstractItemModel::modelReset, this, [&] { ++resets; });
        m->show(place->at("b"));
        settle();
        rows.clear();
        m->show(place->at("d"));
        settle();
        QVERIFY2(rows.size() <= 2 && rows.contains(1) && rows.contains(3), qPrintable(QString::number(rows.size())));
        rows.clear();
        rewrite(d, "a", "other words");
        settle(30);
        QTRY_VERIFY(!m->looks->isBusy());
        settle();
        QCOMPARE(rows, QSet<int>{0});
        QCOMPARE(resets, 0);
    }
    void whatIsOnALayerCanBeCleared()
    {
        ClearList list;
        QVERIFY(!list.any());
        m->show(place->at("a"));
        m->show(place->at("b"), true);
        settle();
        QVERIFY(list.any());
        const auto on = [&](int row) { return list.data(list.index(row), ClearList::OnRole).toBool(); };
        QVERIFY(on(0) && on(4) && !on(1));
        list.clear(0);
        settle();
        QVERIFY(!on(0) && on(4));
        list.clear(-1);
        settle();
        QVERIFY(!list.any());
    }
    /// The small window for fixing words belongs to another module; here is what asks for it.
    void quickEditOnlyWhereThereAreWords()
    {
        QSignalSpy asked(m, &ShowModel::quickWanted);
        QVERIFY(!m->canQuickEdit(m->slides->list()[0]));
        m->quickEdit(m->slides->idAt(0));
        QCOMPARE(asked.size(), 0);
        place->context.quickEdit = [](const QString &, PresentationDocument *, const QRectF &, const QRectF &, QQuickWindow *) {};
        d->edit("Empty", [](ProPresentation &p) { auto s = *p.cues[1].slide(); s.setElements({}); p.cues[1].setSlide(s); });
        settle();
        QVERIFY(m->canQuickEdit(m->slides->list()[0]) && !m->canQuickEdit(m->slides->list()[1]));
        m->quickEdit(m->slides->idAt(1));
        place->context.ui()->setMode("bible");
        m->quickEdit(m->slides->idAt(0));
        QCOMPARE(asked.size(), 0);
        place->context.ui()->setMode("show");
        m->quickEdit(m->slides->idAt(0));
        QCOMPARE(asked.size(), 1);
        QCOMPARE(asked[0][0].toInt(), 0);
        QVERIFY(!place->live.slide());
    }
    void options()
    {
        m->options->setSize(5000);
        QCOMPARE(m->options->size(), ShowOptions::biggest);
        m->options->setStyle("text");
        QCOMPARE(m->options->style(), QStringLiteral("text"));
        m->options->setStyle("nonsense");
        QCOMPARE(m->options->style(), QStringLiteral("text"));
        QCOMPARE(m->options->screenList().size() > 0, true);
        QCOMPARE(m->options->screen()["id"].toString(), text(*m->options->previewScreen()));
    }
};
AMVON_TEST(ShowModelTests)

/// Going on by itself.
class AdvanceTests : public QObject {
    Q_OBJECT
    std::unique_ptr<Place> place;
    AutoAdvance *advance = nullptr;
    ShowModel *m = nullptr;
    PresentationDocument *d = nullptr;
    int at() const { return place->live.slide() ? place->live.slide()->index : -1; }
    QString id(const QString &w) const { return idOf(d->content(), w); }
    void show(int row, std::optional<bool> announce = {}) { m->rebuild(); const auto e = m->slides->list()[row]; m->show(e, announce); }
private slots:
    void init()
    {
        place = std::make_unique<Place>();
        m = place->model.get();
        advance = m->clock;
        d = place->open(brief("S", "V:a,b,c"));
    }
    void cleanup() { place.reset(); }
    void runsThroughAndLoops()
    {
        m->changes->setAdvance(0.1, std::nullopt, true);
        QVERIFY(d->content().cues[1].advance()->target == ProAdvance::Target::Next && d->content().cues[2].advance()->target == ProAdvance::Target::First);
        show(0);
        QCOMPARE(advance->run(false)->seconds, 0.1);
        QTRY_COMPARE(at(), 1);
        QTRY_COMPARE(at(), 2);
        QTRY_COMPARE(at(), 0);
        QCOMPARE(m->changes->advanceSummary(), QStringLiteral("Every %1 s").arg(numbers::text(0.1)));
        place->live.clear(OutputLayer::Slide);
        settle();
        QVERIFY(!advance->run(false));
    }
    void stopsAtTheEndAndWhilePaused()
    {
        m->changes->setAdvance(0.05, std::nullopt, false);
        advance->setPaused(true);
        show(1);
        settle(150);
        QCOMPARE(at(), 1);
        QVERIFY(!advance->run(false));
        advance->setPaused(false);
        QTRY_COMPARE(at(), 2);
        settle(150);
        QCOMPARE(at(), 2);
    }
    void goingBySlideRestartsTheClockAndOneSlideCanWait()
    {
        m->changes->setAdvance(0.2, Cues{id("a")}, false);
        show(0);
        settle(60);
        show(2);
        settle();
        QVERIFY(!advance->run(false));
        settle(250);
        QCOMPARE(at(), 2);
        m->rebuild();
        QCOMPARE(m->changes->advanceSummary(), QStringLiteral("Some slides"));
        m->changes->setAdvance(std::nullopt, std::nullopt, false);
        for (const auto &c : d->content().cues) QVERIFY(!c.advance());
    }
    void announcementsAdvanceBesideTheMainSlide()
    {
        m->changes->setAdvance(0.05, Cues{id("a"), id("b")}, false);
        show(2);
        show(0, true);
        QTRY_VERIFY(place->live.announcement()->index == 2);
        QCOMPARE(at(), 2);
    }
};
AMVON_TEST(AdvanceTests)
#include "ShowModelTests.moc"
