#include "ProFormat/Pro.h"
#include "Tests.h"
#include <QDir>
using namespace amvon;

class FormatTests : public QObject {
    Q_OBJECT
    static QByteArray bytes(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
private slots:
    void untouchedFilesKeepTheirBytes_data()
    {
        QTest::addColumn<QString>("file");
        QStringList files;
        for (const auto &i : QDir(QStringLiteral(AMVON_SAMPLES)).entryInfoList({"*.pro"}, QDir::Files)) files.append(i.absoluteFilePath());
        // A folder of real songs can be checked too; nothing of it is printed.
        if (const QString extra = qEnvironmentVariable("AMVON_PRO_FILES"); !extra.isEmpty()) for (const auto &i : QDir(extra).entryInfoList({"*.pro"}, QDir::Files)) files.append(i.absoluteFilePath());
        int n = 0;
        for (const auto &f : files) QTest::addRow("%d", n++) << f;
    }
    void untouchedFilesKeepTheirBytes()
    {
        QFETCH(QString, file);
        const auto d = bytes(file);
        const auto p = ProPresentation::parse(d);
        QVERIFY(p);
        QVERIFY(p->encoded() == d);
        // Everything read and written back through the typed views stays the same too.
        auto q = *p;
        for (auto &c : q.cues) { if (auto s = c.slide()) { s->setElements(s->elements()); c.setSlide(s); } c.setActions(c.actions()); }
        for (auto &g : q.groups) g.setCueIDs(g.cueIDs());
        QVERIFY(ProPresentation::parse(q.encoded()) == q);
    }
    void damagedDataIsRefused()
    {
        QString why;
        QVERIFY(!WireMessage::parse(QByteArray("\x0a\x05" "ab", 4), &why));
        QCOMPARE(why, QStringLiteral("truncated"));
        QVERIFY(!WireMessage::parse(QByteArray("\x0b", 1)));
        QVERIFY(!WireMessage::parse(QByteArray("\x00", 1)));
        QVERIFY(!ProPresentation::parse("not a song"));
        QVERIFY(WireMessage::parse(QByteArray())->isEmpty());
    }
    void unknownFieldsAndTheirOrderStay()
    {
        WireMessage m;
        m.setInt(9, -1); m.setString(3, "a"); m.setReal(50, 2.5); m.setSingle(4, 1.5f);
        QCOMPARE(m.fields.size(), 4);
        QCOMPARE(m.fields[0].number, 3); QCOMPARE(m.fields[1].number, 4); QCOMPARE(m.fields[2].number, 9); QCOMPARE(m.fields[3].number, 50);
        m.setString(3, "b");
        const auto back = WireMessage::parse(m.encoded());
        QVERIFY(back == m);
        QCOMPARE(*back->string(3), QStringLiteral("b"));
        QCOMPARE(*back->integer(9), -1);
        QCOMPARE(*back->real(50), 2.5);
        QCOMPARE(*back->single(4), 1.5f);
        m.setString(3, std::nullopt);
        QVERIFY(!m.has(3));
    }
    void repeatedFieldsKeepTheirPlace()
    {
        WireMessage m, a, b;
        a.setInt(1, 1); b.setInt(1, 2);
        m.setInt(1, 5); m.setMessages(2, {a, b}); m.setInt(3, 6);
        QCOMPARE(m.fields[1].number, 2); QCOMPARE(m.fields[3].number, 3);
        m.setMessages(2, {b});
        QCOMPARE(m.fields.size(), 3); QCOMPARE(m.fields[2].number, 3);
        QCOMPARE(m.messages(2).size(), 1);
    }
    void newPresentation()
    {
        ProPresentation p(QStringLiteral("Test"));
        QCOMPARE(p.name(), QStringLiteral("Test"));
        const auto seq = p.sequence();
        QCOMPARE(seq.size(), 1);
        QCOMPARE(seq[0].group.name(), QStringLiteral("Verse 1"));
        QCOMPARE(seq[0].cue.slide()->size(), (ProSize{1920, 1080}));
        QVERIFY(seq[0].cue.isEnabled());
        QVERIFY(ProPresentation::parse(p.encoded()) == p);
    }
    void arrangementsRepeatGroups()
    {
        ProPresentation p(QStringLiteral("Test"));
        ProGroup chorus(QStringLiteral("Chorus"), ProColor(1, 0, 0));
        const auto c = ProCue::blank();
        chorus.setCueIDs({c.id()});
        p.cues.append(c); p.groups.append(chorus);
        const ProArrangement a(QStringLiteral("Live"), {chorus.id(), p.groups[0].id(), chorus.id()});
        p.arrangements = {a};
        QCOMPARE(p.sequence().size(), 2);
        QCOMPARE(p.sequence(a.id()).size(), 3);
        p.setSelectedArrangementID(a.id());
        QCOMPARE(p.sequence().size(), 3);
        QCOMPARE(p.sequence(QString()).size(), 2);
    }
    void elements()
    {
        ProElement e(QStringLiteral("Lyrics"), {100, 200, 1000, 300}, QByteArray("{\\rtf1 a}"));
        QCOMPARE(e.frame(), (ProRect{100, 200, 1000, 300}));
        QCOMPARE(e.opacity(), 1.0);
        QCOMPARE(e.verticalAlignment(), ProElement::VerticalAlignment::Middle);
        QCOMPARE(e.path().size(), 4);
        QVERIFY(!e.path()[2].isCurved());
        e.setFillColor(ProColor(1, 0, 0)); QCOMPARE(*e.fillColor(), ProColor(1, 0, 0));
        e.setFillMedia(ProMedia(QUrl::fromLocalFile("/tmp/a b.png"), ProMedia::Content::Image));
        QVERIFY(!e.fillColor());
        QCOMPARE(e.fillMedia()->url()->toLocalFile(), QUrl::fromLocalFile("/tmp/a b.png").toLocalFile());
        e.setCapitalization(ProElement::Capitalization::AllCaps); e.setFontSize(80); e.setAlignment(ProElement::Alignment::Center); e.setSmallestText(20);
        const ProElement f(*WireMessage::parse(e.raw.encoded()));
        QCOMPARE(f.capitalization(), ProElement::Capitalization::AllCaps);
        QCOMPARE(*f.fontSize(), 80.0); QCOMPARE(*f.alignment(), ProElement::Alignment::Center); QCOMPARE(*f.smallestText(), 20.0);
        e.setCapitalization(ProElement::Capitalization::None);
        QVERIFY(!e.raw.at({1, 13, 3})->has(2));
    }
    void pathsOfBothSystems()
    {
        auto with = [](const char *s) { ProMedia m; m.raw.edit({2}, [&](WireMessage &u) { u.setString(1, QString::fromUtf8(s)); }); return *m.url(); };
        QCOMPARE(with("file:///Users/x/My%20Media/a.mp4").path(), QStringLiteral("/Users/x/My Media/a.mp4"));
        QVERIFY(with("file:///C:/Users/x/a.mp4").isLocalFile());
        QVERIFY(with("C:\\Users\\x\\a.mp4").isLocalFile());
        QVERIFY(with("/Users/x/a.mp4").isLocalFile());
        QCOMPARE(with("https://example.com/a.mp4").scheme(), QStringLiteral("https"));
    }
    void announcementsAndScripture()
    {
        ProPresentation p(QStringLiteral("Test"));
        QVERIFY(!p.isAnnouncement());
        p.setAnnouncement(true);
        QVERIFY(ProPresentation::isAnnouncement(p.encoded()));
        p.setAnnouncement(false);
        QVERIFY(!p.raw.has(19));
        p.cues[0].setScripture(true);
        QVERIFY(p.isScripture(p.cues[0])); QVERIFY(!p.isScripture());
    }
};
AMVON_TEST(FormatTests)
#include "FormatTests.moc"
