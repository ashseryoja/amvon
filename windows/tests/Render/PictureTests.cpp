#include "Design/Fonts.h"
#include "Golden.h"
#include "Render/Fontbook.h"
#include "Render/SlideRenderer.h"
#include "Tests.h"
#include <QElapsedTimer>
#include <QPainter>
#include <QTemporaryDir>
#include <algorithm>

using namespace amvon;
using namespace amvon::tests;

/// Slides look as the Mac app draws them (tests/Render/mac, command "pictures").
class PictureTests : public QObject {
    Q_OBJECT
    static ProSlide slide(const QString &name)
    {
        for (const auto &v : QJsonDocument::fromJson(file(tests::data("golden/slides/slides.json"))).array()) if (const auto o = v.toObject(); o["name"] == name) return ProSlide(WireMessage::parse(QByteArray::fromBase64(o["slide"].toString().toLatin1())).value());
        return ProSlide(ProSize{1, 1});
    }
    static SlideRenderer renderer()
    {
        SlideRenderer r;
        const QString path = tests::data("golden/slides/picture.png");
        r.image = [path](const ProMedia &) { return ImageCache::shared().image(path); };
        return r;
    }
    static QImage plain(const QImage &i) { return i.convertToFormat(QImage::Format_ARGB32); }
private slots:
    void initTestCase() { Fonts::load(); }
    void asOnTheMac_data()
    {
        QTest::addColumn<QString>("name");
        for (const auto &v : QJsonDocument::fromJson(file(tests::data("golden/slides/slides.json"))).array()) { const QString n = v.toObject()["name"].toString(); QTest::newRow(qPrintable(n)) << n; }
    }
    void asOnTheMac()
    {
        QFETCH(QString, name);
        const auto s = slide(name);
        for (const auto &e : s.elements()) if (e.rtf()) if (const auto f = RichText::display(e).styleAt(0).character.font; !fontbook::isInstalled(f)) QSKIP("needs a font this computer does not have");
        const QImage ours = plain(renderer().draw(s, {480, 270})), theirs = plain(QImage(tests::data("golden/slides/") + name + QStringLiteral(".png")));
        QCOMPARE(ours.size(), theirs.size());
        // Edges are smoothed a little differently everywhere, so a pixel may look like any of its neighbours.
        QImage off(ours.size(), QImage::Format_RGB32);
        double sum = 0;
        int far = 0;
        for (int y = 0; y < ours.height(); ++y) for (int x = 0; x < ours.width(); ++x) {
            const QRgb a = ours.pixel(x, y);
            int least = 255;
            for (int v = qMax(0, y - 1); v <= qMin(ours.height() - 1, y + 1); ++v) for (int u = qMax(0, x - 1); u <= qMin(ours.width() - 1, x + 1); ++u) {
                const QRgb b = theirs.pixel(u, v);
                least = qMin(least, qMax(qMax(std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b))), std::abs(qBlue(a) - qBlue(b))));
            }
            const QRgb b = theirs.pixel(x, y);
            sum += (std::abs(qRed(a) - qRed(b)) + std::abs(qGreen(a) - qGreen(b)) + std::abs(qBlue(a) - qBlue(b))) / 3.0;
            if (least > 24) ++far;
            off.setPixel(x, y, qRgb(qMin(255, least * 6), qMin(255, least * 6), qMin(255, least * 6)));
        }
        const double mean = sum / (ours.width() * ours.height()), part = 100.0 * far / (ours.width() * ours.height());
        if (qEnvironmentVariableIsSet("AMVON_WRITTEN")) {
            QImage all(ours.width(), ours.height() * 3 + 20, QImage::Format_RGB32);
            all.fill(Qt::magenta);
            QPainter p(&all);
            p.drawImage(0, 0, ours); p.drawImage(0, ours.height() + 10, theirs); p.drawImage(0, 2 * ours.height() + 20, off);
            p.end();
            all.save(qEnvironmentVariable("AMVON_WRITTEN") + u'/' + name + QStringLiteral(".png"));
            qInfo("%s: mean %.2f, %.2f %% far", qPrintable(name), mean, part);
        }
        // Letters stand between pixels here, and on the edge of one on the Mac.
        const auto all = s.elements();
        const bool hasWords = std::any_of(all.begin(), all.end(), [](const ProElement &e) { return e.rtf().has_value(); });
        QVERIFY2(hasWords ? mean < 4.5 && part < 1.3 : mean < 1.5 && part < 0.5, qPrintable(QStringLiteral("mean difference %1, %2 % of the pixels look different").arg(mean).arg(part)));
    }
    void whatIsAskedFor()
    {
        // Live words, hidden words, objects left out, no background.
        auto s = slide(QStringLiteral("words with fills"));
        auto r = renderer();
        const auto usual = r.draw(s, {480, 270});
        QCOMPARE(qAlpha(usual.pixel(2, 100)), 255);
        r.drawsBackground = false;
        const auto bare = r.draw(s, {480, 270});
        QCOMPARE(qAlpha(bare.pixel(300, 5)), 0);
        r.hidesText = [](const ProElement &) { return true; };
        const auto empty = r.draw(s, {480, 270});
        // Only the box behind the words that are cut out is left, and whole.
        for (int x = 10; x < 230; ++x) QVERIFY(qAlpha(empty.pixel(x, 135)) > 250);
        QCOMPARE(qAlpha(empty.pixel(360, 135)), 0);
        r.hidesText = nullptr;
        r.liveText = [](const ProElement &e) { return std::optional(RichText(QStringLiteral("I"), RichText::display(e).styleAt(0))); };
        QVERIFY(r.draw(s, {480, 270}) != bare);
        r.isVisible = [](const ProElement &) { return false; };
        const auto none = r.draw(s, {480, 270});
        QImage clear(480, 270, QImage::Format_ARGB32_Premultiplied);
        clear.fill(Qt::transparent);
        QCOMPARE(none, clear);
        // Another shape of the picture: the slide stands in the middle and the background fills the rest.
        const auto wide = renderer().draw(s, {600, 270});
        QCOMPARE(wide.pixel(3, 3), usual.pixel(240, 3));
        QCOMPARE(wide.copy(60, 0, 480, 270), usual);
    }
    void picturesFromFiles()
    {
        const QTemporaryDir place;
        const QString dir = place.path();
        const QString path = dir + QStringLiteral("/a.png");
        auto &cache = ImageCache::shared();
        QVERIFY(cache.image(path).isNull());
        QImage i(5000, 100, QImage::Format_RGB32);
        i.fill(Qt::red);
        QVERIFY(i.save(path));
        // The file arrived later. Big ones come smaller.
        const auto read = cache.image(path);
        QCOMPARE(read.width(), 3840);
        QCOMPARE(read.pixel(100, 30), qRgb(255, 0, 0));
        QCOMPARE(cache.image(path).cacheKey(), read.cacheKey());
        QCOMPARE(cache.reduced(read, 0.6).width(), 3840);
        QCOMPARE(cache.reduced(read, 0.2).width(), 960);
        QCOMPARE(cache.reduced(read, 0.2).cacheKey(), cache.reduced(read, 0.2).cacheKey());
        // Another file in its place is read when somebody looks again; until then, and when it goes away, there is the picture that was read.
        QVERIFY(!cache.lookAgain());
        QImage other(64, 32, QImage::Format_RGB32);
        other.fill(Qt::blue);
        QVERIFY(other.save(path));
        QCOMPARE(cache.image(path).width(), 3840);
        QVERIFY(cache.lookAgain());
        QCOMPARE(cache.image(path).size(), QSize(64, 32));
        QVERIFY(!cache.lookAgain());
        QVERIFY(QFile::remove(path));
        QVERIFY(!cache.lookAgain());
        QCOMPARE(cache.image(path).size(), QSize(64, 32));
    }
    void speed()
    {
        // Only for looking: AMVON_SPEED=1
        if (!qEnvironmentVariableIsSet("AMVON_SPEED")) QSKIP("AMVON_SPEED is not set");
        for (const QString &name : {QStringLiteral("a song"), QStringLiteral("words with fills"), QStringLiteral("shadows"), QStringLiteral("pictures"), QStringLiteral("feathers")}) for (const QSize &size : {QSize(320, 180), QSize(1920, 1080), QSize(3840, 2160)}) {
            const auto s = slide(name);
            const auto r = renderer();
            r.draw(s, size);
            QElapsedTimer t;
            t.start();
            int n = 0;
            while (t.elapsed() < 250) { r.draw(s, size); ++n; }
            qInfo("%s %dx%d: %.2f ms", qPrintable(name), size.width(), size.height(), double(t.nsecsElapsed()) / 1e6 / n);
        }
    }
};
AMVON_TEST(PictureTests)
#include "PictureTests.moc"
