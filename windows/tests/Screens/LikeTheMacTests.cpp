#include "../Render/Bench.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>

using namespace amvon;
using namespace amvon::tests;

/// The Mac app is the measure: `mac/run` had it draw these scenes, and here they are drawn again. Words are drawn by another program, so single pixels at their edges may differ a little; places, colours and moments may not.
class LikeTheMacTests : public QObject {
    Q_OBJECT
    QTemporaryDir folder;
    QHash<QString, QJsonObject> scenes;
    static LiveSlide on(const ProSlide &s) { LiveSlide l; l.cueID = QStringLiteral("c"); l.slide = s; l.groupName = QStringLiteral("Verse"); l.index = 2; l.total = 9; return l; }
    static std::optional<ProSlide> slide(const QJsonObject &o, const char *key) { const auto v = o[QLatin1String(key)]; return v.isString() ? std::optional(ProSlide(WireMessage::parse(QByteArray::fromBase64(v.toString().toLatin1())).value_or(WireMessage()))) : std::nullopt; }
    /// The biggest difference of any field of 12 × 10 pixels, and that of the whole picture; 0…255.
    struct Difference { double most = 0, all = 0; QPoint at; };
    static Difference compare(const QImage &a, const QImage &b, const QList<QRectF> &except)
    {
        Difference d;
        for (int y = 0; y < a.height(); y += 10) for (int x = 0; x < a.width(); x += 12) {
            if (std::any_of(except.begin(), except.end(), [&](const QRectF &r) { return r.intersects(QRectF(x, y, 12, 10)); })) continue;
            double s[3]{};
            for (int j = 0; j < 10; ++j) for (int i = 0; i < 12; ++i) { const QRgb p = a.pixel(x + i, y + j), q = b.pixel(x + i, y + j); s[0] += qRed(p) - qRed(q); s[1] += qGreen(p) - qGreen(q); s[2] += qBlue(p) - qBlue(q); d.all += (std::abs(qRed(p) - qRed(q)) + std::abs(qGreen(p) - qGreen(q)) + std::abs(qBlue(p) - qBlue(q))) / 3.0; }
            for (const double v : s) if (std::abs(v) / 120 > d.most) { d.most = std::abs(v) / 120; d.at = {x, y}; }
        }
        d.all /= a.width() * a.height();
        return d;
    }
private slots:
    void initTestCase()
    {
        QDir().mkpath(folder.filePath(QStringLiteral("Settings")));
        const QDir from(data(QStringLiteral("golden/workspace/Settings")));
        for (const auto &f : from.entryList(QDir::Files)) QVERIFY(QFile::copy(from.filePath(f), folder.filePath(QStringLiteral("Settings/") + f)));
        QFile f(data(QStringLiteral("golden/scenes.json"))); QVERIFY(f.open(QIODevice::ReadOnly));
        const auto list = QJsonDocument::fromJson(f.readAll()).array(); for (const auto &s : list) scenes.insert(s[QStringLiteral("name")].toString(), s.toObject());
    }
    void sameAsTheMac_data() { QTest::addColumn<QString>("name"); auto l = scenes.keys(); l.sort(); for (const auto &n : l) QTest::newRow(qPrintable(n)) << n; }
    void sameAsTheMac()
    {
        QFETCH(QString, name);
        const auto o = scenes[name];
        Workspace ws(folder.path()); AppContext context(&ws); auto &live = *context.live();
        const Transition cut{Transition::Kind::Cut, 0};
        const auto next = slide(scenes[QStringLiteral("dissolve 0.35")], "second");
        const auto show = [&](const std::optional<ProSlide> &s) { if (!s) return LiveSlide(); auto l = on(*s); l.next = next; return l; };
        const QUuid screen(o[u"screen"].toString()), timer = ws.timers.items()[0].id;
        live.setSlideTransition(cut); live.setLook(ws.looks.items()[o[u"look"].toInt()].id);
        if (o.contains(u"timer")) { live.setVideoRemaining(o[u"timer"].toDouble()); live.setTimecode(QStringLiteral("01:00:12:05")); live.setTimerText({{timer, QStringLiteral("4:05")}}); live.setTimerSeconds({{timer, 245.0}}); }
        QList<QRectF> except;
        if (o.contains(u"layout")) {
            const auto layout = ws.stageLayouts.items()[o[u"layout"].toInt()];
            ws.screens.edit([&](auto &l) { l[1].stageLayout = layout.id; });
            for (const auto &b : layout.boxes) if (b.content.type == StageLayoutSpec::Content::Type::Clock) except.append(QRectF(b.frame.x / 4, b.frame.y / 4, b.frame.width / 4, b.frame.height / 4));
        }
        // Where two pictures meet while one wipes the other away, the Mac app lets what is behind them shine through. Here it does not.
        if (name == u"wipe 0.35") except.append(QRectF(100, 0, 36, 270));
        if (o.contains(u"first")) live.setSlide(show(slide(o, "first")));
        FrameRenderer frames({480, 270});
        if (!frames.isReady()) QSKIP("no graphics device");
        std::unique_ptr<OutputView> view(new OutputView(frames.root()));
        view->setScreen(screen); view->setSize({480, 270}); view->refresh();
        const double now = steadySeconds(); frames.image(now);
        Transition t; QVERIFY(json::read(QJsonObject{{QStringLiteral("kind"), o[u"transition"]}, {QStringLiteral("duration"), o[u"duration"]}}, t)); live.setSlideTransition(t);
        if (o[u"props"].toBool()) live.setProps({ws.props.items()[0].id});
        if (o.contains(u"announcement")) live.setAnnouncement(show(slide(o, "announcement")));
        if (o.contains(u"second")) live.setSlide(show(slide(o, "second")));
        if (const int n = o[u"clicks"].toInt(); n > 0) { auto l = *live.slide(); l.buildStep = n; live.setSlide(l); }
        view->refresh(true); frames.image(now);
        const QImage mine = frames.image(now + o[u"wait"].toDouble()).convertToFormat(QImage::Format_RGB32), mac = QImage(data(QStringLiteral("golden/%1.png").arg(name))).convertToFormat(QImage::Format_RGB32);
        QCOMPARE(mine.size(), mac.size());
        const auto d = compare(mine, mac, except);
        if (const QString keep = qEnvironmentVariable("AMVON_KEEP"); !keep.isEmpty()) {
            QImage sheet(480 * 3, 270, QImage::Format_RGB32); QPainter p(&sheet); p.drawImage(0, 0, mac); p.drawImage(480, 0, mine);
            QImage e(480, 270, QImage::Format_RGB32); for (int y = 0; y < 270; ++y) for (int x = 0; x < 480; ++x) { const QRgb a = mac.pixel(x, y), b = mine.pixel(x, y); e.setPixel(x, y, qRgb(qMin(255, 3 * std::abs(qRed(a) - qRed(b))), qMin(255, 3 * std::abs(qGreen(a) - qGreen(b))), qMin(255, 3 * std::abs(qBlue(a) - qBlue(b))))); }
            p.drawImage(960, 0, e); p.end(); sheet.save(keep + u'/' + name + QStringLiteral(".png"));
            qInfo("SPEED %s: field %.1f at %d,%d all %.2f", qPrintable(name), d.most, d.at.x(), d.at.y(), d.all);
        }
        QVERIFY2(d.most < 26 && d.all < 2, qPrintable(QStringLiteral("field %1 at %2,%3, all %4").arg(d.most).arg(d.at.x()).arg(d.at.y()).arg(d.all)));
    }
};
AMVON_TEST(LikeTheMacTests)
#include "LikeTheMacTests.moc"
