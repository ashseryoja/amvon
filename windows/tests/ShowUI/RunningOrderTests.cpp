#include "Sample.h"
#include <QMimeData>

using namespace amvon;
using namespace amvon::tests;

static QStringList all(const QStringList &l) { return l; }

class RunningOrderTests : public QObject {
    Q_OBJECT
    static ProPresentation sample() { return brief(QStringLiteral("S"), QStringLiteral("Verse:a,b,c Chorus:d,e Bridge:f")); }
    static Cues ids(const ProPresentation &p, const QString &words) { Cues r; for (const auto &w : words.split(u',')) r.insert(idOf(p, w)); return r; }
    static QStringList list(const ProPresentation &p, const QString &words) { QStringList r; for (const auto &w : words.split(u',')) r.append(idOf(p, w)); return r; }
private slots:
    void movesInsideAndBetweenGroups()
    {
        auto p = sample();
        order::moveSlides(p, list(p, "a"), Spot{p.groups[0].id(), 3});
        QCOMPARE(outline(p), QStringLiteral("Verse:b,c,a Chorus:d,e Bridge:f"));
        order::moveSlides(p, list(p, "b,a"), Spot{p.groups[1].id(), 1});
        QCOMPARE(outline(p), QStringLiteral("Verse:c Chorus:d,b,a,e Bridge:f"));
        QCOMPARE(outline(reread(p)), outline(p));
        QCOMPARE(p.cues.size(), 6);
    }
    void emptiedGroupsDisappearFromArrangementsToo()
    {
        auto p = sample();
        const auto g = groupIDs(p);
        const QString a = order::addArrangement(p, "A", all({g[2], g[0], g[2], g[1]}));
        order::moveSlides(p, list(p, "f"), Spot{g[0], 0});
        QCOMPARE(outline(p), QStringLiteral("Verse:f,a,b,c Chorus:d,e"));
        QCOMPARE(order::arrangement(p, a)->groupIDs(), all({g[0], g[1]}));
    }
    void groupsThatWereEmptyBeforeStay()
    {
        auto p = sample();
        p.groups.append(ProGroup("Later", ProColor::white()));
        order::deleteSlides(p, ids(p, "f"));
        QCOMPARE(groupNames(p), all({"Verse", "Chorus", "Later"}));
        QCOMPARE(p.cues.size(), 5);
    }
    void copiesGetTheirOwnIdentifiers()
    {
        auto p = sample();
        const QString id = idOf(p, "a");
        const auto made = order::duplicateSlides(p, ids(p, "a,b"));
        QCOMPARE(outline(p), QStringLiteral("Verse:a,b,a,b,c Chorus:d,e Bridge:f"));
        const auto &was = *p.cue(id), &now = *p.cue(made[0]);
        QVERIFY(was.id() != now.id());
        QVERIFY(was.slide()->id() != now.slide()->id());
        QVERIFY(was.slide()->elements()[0].id() != now.slide()->elements()[0].id());
        QCOMPARE(now.raw.encoded().size(), was.raw.encoded().size());
        QVERIFY(reread(p) == p);
    }
    void groupingSplitsAndArrangementsStillPlayEverything()
    {
        auto p = sample();
        const auto g = groupIDs(p);
        const QString a = order::addArrangement(p, "A", all({g[0], g[1], g[0]})), before = running(p, a);
        order::assign(p, ids(p, "b"), kind("Tag", ProColor::white(), "T"));
        QCOMPARE(outline(p), QStringLiteral("Verse:a Tag:b Verse:c Chorus:d,e Bridge:f"));
        QCOMPARE(running(p, a), before);
        QCOMPARE(p.groups[1].hotKey(), std::optional(20));
        const auto now = groupIDs(p);
        QCOMPARE(QSet<QString>(now.begin(), now.end()).size(), 5);
        QCOMPARE(now[0], g[0]);
    }
    void groupingWholeGroupsRenamesAndNeighboursMerge()
    {
        auto p = sample();
        const auto g = groupIDs(p);
        const QString a = order::addArrangement(p, "A"), whole = QStringLiteral("a,b,c,d,e,f");
        order::assign(p, ids(p, "d,e"), kind("Refrain"));
        QCOMPARE(outline(p), QStringLiteral("Verse:a,b,c Refrain:d,e Bridge:f"));
        QCOMPARE(p.groups[1].id(), g[1]);
        order::assign(p, ids(p, "d"), kind("Verse", ProColor(0.4, 0.4, 0.45)));
        QCOMPARE(outline(p), QStringLiteral("Verse:a,b,c,d Refrain:e Bridge:f"));
        QCOMPARE(running(p, a), whole);
        order::assign(p, ids(p, "d,e,f"), kind("End"));
        QCOMPARE(outline(p), QStringLiteral("Verse:a,b,c End:d,e,f"));
        QCOMPARE(running(p, a), whole);
    }
    /// Slides take the chosen colour even behind a group that only has the same name.
    void anotherColourIsAnotherGroup()
    {
        auto p = sample();
        const auto green = kind("Verse", ProColor(0.1, 0.7, 0.3));
        order::assign(p, ids(p, "d,e"), green);
        QCOMPARE(outline(p), QStringLiteral("Verse:a,b,c Verse:d,e Bridge:f"));
        QVERIFY(!order::isNear(*p.groups[0].color(), green.color) && order::isNear(*p.groups[1].color(), green.color));
        // A colour that went through a file is still the same colour.
        p = reread(p);
        order::assign(p, ids(p, "f"), green);
        QCOMPARE(outline(p), QStringLiteral("Verse:a,b,c Verse:d,e,f"));
    }
    void groupsMoveCopyAndGo()
    {
        auto p = sample();
        const auto g = groupIDs(p);
        const QString a = order::addArrangement(p, "A", all({g[1], g[0], g[1]}));
        order::moveGroups(p, {g[2]}, 0);
        QCOMPARE(groupNames(p), all({"Bridge", "Verse", "Chorus"}));
        order::moveGroups(p, {g[2], g[0]}, 3);
        QCOMPARE(groupNames(p), all({"Chorus", "Bridge", "Verse"}));
        QCOMPARE(order::duplicateGroup(p, g[1]).size(), 2);
        QCOMPARE(outline(p), QStringLiteral("Chorus:d,e Chorus:d,e Bridge:f Verse:a,b,c"));
        QCOMPARE(p.cues.size(), 8);
        order::deleteGroup(p, g[1]);
        QCOMPARE(running(p, a), QStringLiteral("a,b,c"));
        QCOMPARE(p.cues.size(), 6);
    }
    void arrangementsRepeatReorderAndSurviveSaving()
    {
        auto p = sample();
        const auto g = groupIDs(p);
        const QString a = order::addArrangement(p, "A", all({g[0], g[1], g[2], g[1]}));
        p.setSelectedArrangementID(a);
        QCOMPARE(running(p), QStringLiteral("a,b,c,d,e,f,d,e"));
        order::changeArrangement(p, a, [](QStringList &l) { order::move(l, {3}, 0); });
        QCOMPARE(order::arrangement(p, a)->groupIDs(), all({g[1], g[0], g[1], g[2]}));
        order::changeArrangement(p, a, [](QStringList &l) { order::move(l, {0}, 4); });
        QCOMPARE(order::arrangement(p, a)->groupIDs(), all({g[0], g[1], g[2], g[1]}));
        const QString b = order::duplicateArrangement(p, a, "B");
        QVERIFY(!b.isEmpty());
        order::renameArrangement(p, a, "First");
        order::deleteArrangement(p, b);
        const auto r = reread(p);
        QCOMPARE(r.arrangements.size(), 1);
        QCOMPARE(r.arrangements[0].name(), QStringLiteral("First"));
        QCOMPARE(running(r), running(p));
        order::deleteArrangement(p, a);
        QVERIFY(!p.selectedArrangementID().has_value());
        QCOMPARE(running(p), QStringLiteral("a,b,c,d,e,f"));
    }
    void entriesMatchTheOrderCoreShowsIn()
    {
        auto p = sample();
        const auto g = groupIDs(p);
        const QString a = order::addArrangement(p, "A", all({g[1], g[0], "missing", g[1]}));
        QHash<QString, std::shared_ptr<const SlideInfo>> cache;
        for (const auto &one : {std::optional(a), std::optional(QString("")), std::optional<QString>()}) {
            const auto e = ShowModel::makeEntries(p, one, {}, cache);
            const auto steps = p.sequence(one);
            QCOMPARE(e.size(), steps.size());
            QSet<QString> seen;
            for (int i = 0; i < e.size(); ++i) { QCOMPARE(e[i].cueID(), steps[i].cue.id()); QCOMPARE(e[i].position, i); seen.insert(e[i].id); }
            QCOMPARE(seen.size(), e.size());
        }
        const auto e = ShowModel::makeEntries(p, a, {}, cache);
        QStringList opened;
        for (const auto &x : e) if (x.opensGroup()) opened.append(x.group.name);
        QCOMPARE(opened, all({"Chorus", "Verse", "Chorus"}));
        QCOMPARE(e.last().group.occurrence, 2);
    }

    // Clipboard
    void looseSlidesJoinTheGroupTheyLandIn()
    {
        const auto a = brief("A", "Verse:a,b Chorus:c,d");
        auto b = brief("B", "Intro:x,y");
        const auto clip = SlideClip::of(list(a, "b,c"), a);
        QVERIFY(clip);
        QCOMPARE(clip->count(), 2);
        QCOMPARE(clip->text(), QStringLiteral("b\n\nc"));
        const auto made = order::paste(b, *clip, idOf(b, "x"));
        QCOMPARE(outline(b), QStringLiteral("Intro:x,b,c,y"));
        for (const auto &c : a.cues) QVERIFY(!made.contains(c.id()));
        QVERIFY(reread(b) == b);
    }
    void completeGroupsStayGroups()
    {
        const auto a = song("A", {{"Verse", {"a", "b"}}, {"Chorus", {"c", "d"}}}, {kind("Chorus", ProColor(1, 0, 0), "C")});
        const auto clip = SlideClip::of(list(a, "c,d"), a);
        auto b = brief("B", "Intro:x End:y");
        order::paste(b, *clip, idOf(b, "x"));
        QCOMPARE(outline(b), QStringLiteral("Intro:x Chorus:c,d End:y"));
        QCOMPARE(b.groups[1].hotKey(), std::optional(3));
        QCOMPARE(b.groups[1].color()->r, 1.0);
        QVERIFY(b.groups[1].id() != a.groups[1].id());
        auto none = brief("E", "");
        order::paste(none, *clip, {});
        QCOMPARE(outline(none), QStringLiteral("Chorus:c,d"));
    }
    void travelsThroughTheClipboard()
    {
        const auto a = brief("A", "Verse:one,two");
        const auto clip = SlideClip::of(list(a, "two"), a);
        const std::unique_ptr<QMimeData> m(clip->mimeData());
        QVERIFY(SlideClip::read(m.get()) == clip);
        QCOMPARE(m->text(), QStringLiteral("two"));
        QVERIFY(!SlideClip::of(QStringList(), a));
    }
    void intoAnEmptyPresentation()
    {
        auto p = brief("E", "");
        order::paste(p, *SlideClip::of(brief("x", "x:one,two").cues, "John 3"), {});
        QCOMPARE(outline(p), QStringLiteral("John 3:one,two"));
    }
};
AMVON_TEST(RunningOrderTests)
#include "RunningOrderTests.moc"
