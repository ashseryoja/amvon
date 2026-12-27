#include "Pages.h"

using namespace amvon;
using namespace amvon::tests;

/// What effects and sizes make of a picture, measured where it is drawn. The numbers are those of the Mac app for the same picture.
class LookTests : public QObject {
    Q_OBJECT
    std::unique_ptr<Pages> p;
    std::shared_ptr<MediaPlayback> now;
    struct RGB { double r, g, b; };
    /// Shows a picture alone in a window of 320 × 180.
    QImage shown(const QString &file, const std::function<void(MediaItem &)> &change)
    {
        auto i = p->b.item(file, MediaItem::Kind::Image);
        change(i);
        if (now) p->b.engine->endPreview(now);
        now = p->b.engine->preview(i);
        if (!p->view) p->open("FeedView", {340, 200}); // ten points of ground at each side
        qobject_cast<mediaui::FeedView *>(p->page())->show(now->feed);
        soon([&] { return now->feed->hasPicture(); });
        for (int n = 0; n < 4; ++n) p->settle(5);
        return p->draw(true).copy(10, 10, 320, 180);
    }
    void compare(const RGB &c, const std::function<void(MediaEffects &)> &e, const RGB &to, const char *what)
    {
        const QString file = p->b.file(QStringLiteral("%1-%2-%3.png").arg(c.r).arg(c.g).arg(c.b));
        make::picture(file, QColor::fromRgbF(float(c.r), float(c.g), float(c.b)), {160, 90});
        const auto x = shown(file, [&](MediaItem &i) { i.editSettings([&](auto &s) { e(s.effects); }); }).pixelColor(160, 90);
        const double off = std::max({std::abs(x.redF() - std::clamp(to.r, 0.0, 1.0)), std::abs(x.greenF() - std::clamp(to.g, 0.0, 1.0)), std::abs(x.blueF() - std::clamp(to.b, 0.0, 1.0))});
        if (off > 0.02) qWarning("%s: %.3f %.3f %.3f instead of %.3f %.3f %.3f", what, x.redF(), x.greenF(), x.blueF(), to.r, to.g, to.b);
        QVERIFY2(off <= 0.02, what);
    }
private slots:
    void init() { p = std::make_unique<Pages>(); }
    void cleanup() { if (now) p->b.engine->endPreview(now); now.reset(); const auto l = p->warnings; p.reset(); QCOMPARE(l.join(u'\n'), QString()); }

    void coloursAreThoseOfTheMac()
    {
        const RGB grey{0.5, 0.5, 0.5}, red{0.8, 0.2, 0.1}, green{0.2, 0.7, 0.3};
        const auto same = [](double v) { return RGB{v, v, v}; };
        compare(grey, [](auto &) {}, grey, "nothing");
        compare(red, [](auto &) {}, red, "nothing, red");
        compare(grey, [](auto &e) { e.brightness = 0.4; }, same(0.676), "brighter");
        compare(grey, [](auto &e) { e.brightness = -0.4; }, same(0.123), "darker");
        compare(grey, [](auto &e) { e.contrast = 1.5; }, same(0.296), "more contrast");
        compare(grey, [](auto &e) { e.contrast = 0.5; }, same(0.632), "less contrast");
        compare(red, [](auto &e) { e.saturation = 0; }, same(0.427), "without colour");
        compare(red, [](auto &e) { e.hue = 60; }, {0.542, 0.447, 0}, "turned colour");
        compare(grey, [](auto &e) { e.monochrome = 1; }, same(0.686), "greyscale");
        compare(red, [](auto &e) { e.monochrome = 1; }, same(0.589), "greyscale of red");
        compare(green, [](auto &e) { e.monochrome = 1; }, same(0.835), "greyscale of green");
        compare(grey, [](auto &e) { e.tintAmount = 1; e.tint = ProColor(0.1, 0.5, 0.7); }, {0.054, 0.335, 0.475}, "tint");
        compare(grey, [](auto &e) { e.sepia = 1; }, {0.583, 0.467, 0.244}, "sepia");
        compare(red, [](auto &e) { e.sepia = 1; }, {0.516, 0.393, 0.175}, "sepia of red");
    }
    void cornersGetDarker()
    {
        const QString file = p->b.file("grey.png");
        make::picture(file, QColor(128, 128, 128), {320, 180});
        const auto at = [](const QImage &i, double part) { return i.pixelColor(std::min(319, 160 + int(160 * part)), 90).redF(); };
        // On the Mac measured on a picture of 1600 × 900, from the middle to its right edge.
        const auto strong = shown(file, [](MediaItem &i) { i.editSettings([](auto &s) { s.effects.vignette = 1; }); });
        QVERIFY(std::abs(at(strong, 0) - 0.499) < 0.02 && std::abs(at(strong, 395.0 / 800) - 0.429) < 0.02 && std::abs(at(strong, 632.0 / 800) - 0.316) < 0.02 && std::abs(at(strong, 790.0 / 800) - 0.226) < 0.02);
        const auto weak = shown(file, [](MediaItem &i) { i.editSettings([](auto &s) { s.effects.vignette = 0.5; }); });
        QVERIFY(std::abs(at(weak, 790.0 / 800) - 0.363) < 0.03);
    }
    void picturesTakeTheirPlace()
    {
        // Half red, half blue, and as high as wide.
        QImage i(200, 200, QImage::Format_RGB32);
        i.fill(Qt::red);
        for (int y = 0; y < 200; ++y) for (int x = 100; x < 200; ++x) i.setPixelColor(x, y, Qt::blue);
        const QString file = p->b.file("half.png");
        QDir().mkpath(QFileInfo(file).path());
        i.save(file);
        const auto is = [](const QColor &c, const QColor &to) { return std::abs(c.red() - to.red()) < 16 && std::abs(c.green() - to.green()) < 16 && std::abs(c.blue() - to.blue()) < 16; };
        const auto black = QColor(Qt::black);
        const auto fill = shown(file, [](MediaItem &x) { x.scaling = MediaScaling::Fill; });
        QVERIFY(is(fill.pixelColor(20, 90), Qt::red) && is(fill.pixelColor(300, 90), Qt::blue));
        const auto fit = shown(file, [](MediaItem &x) { x.scaling = MediaScaling::Fit; });
        p->shot("fit");
        QVERIFY(is(fit.pixelColor(20, 90), black) && is(fit.pixelColor(100, 90), Qt::red) && is(fit.pixelColor(220, 90), Qt::blue) && is(fit.pixelColor(300, 90), black));
        const auto turned = shown(file, [](MediaItem &x) { x.scaling = MediaScaling::Fit; x.editSettings([](auto &s) { s.flipHorizontal = true; }); });
        QVERIFY(is(turned.pixelColor(100, 90), Qt::blue) && is(turned.pixelColor(220, 90), Qt::red));
        // The sides show the picture itself, blurred and darker.
        const auto soft = shown(file, [](MediaItem &x) { x.scaling = MediaScaling::FitWithBlur; });
        p->shot("blurred-sides");
        const auto left = soft.pixelColor(10, 90), right = soft.pixelColor(310, 90);
        QVERIFY(is(soft.pixelColor(110, 90), Qt::red) && is(soft.pixelColor(210, 90), Qt::blue));
        QVERIFY2(left.redF() > 0.4 && left.redF() < 0.97 && left.blueF() < 0.1 && right.blueF() > 0.4 && right.blueF() < 0.97 && right.redF() < 0.1, qPrintable(left.name() + u' ' + right.name()));
    }
    void blurIsSoft()
    {
        QImage i(320, 180, QImage::Format_RGB32);
        i.fill(Qt::black);
        for (int y = 0; y < 180; ++y) for (int x = 160; x < 320; ++x) i.setPixelColor(x, y, Qt::white);
        const QString file = p->b.file("edge.png");
        QDir().mkpath(QFileInfo(file).path());
        i.save(file);
        const auto sharp = shown(file, [](MediaItem &) {});
        QVERIFY(sharp.pixelColor(150, 90).red() < 5 && sharp.pixelColor(170, 90).red() > 250);
        const auto soft = shown(file, [](MediaItem &x) { x.editSettings([](auto &s) { s.effects.blur = 1; }); });
        // Nine points wide: an even slope, and the far sides stay as they are.
        for (int x = 130; x < 190; ++x) QVERIFY(soft.pixelColor(x + 1, 90).red() >= soft.pixelColor(x, 90).red());
        QVERIFY(soft.pixelColor(150, 90).red() > 25 && soft.pixelColor(170, 90).red() < 245 && soft.pixelColor(100, 90).red() < 5 && soft.pixelColor(220, 90).red() > 250);
    }
};
AMVON_TEST(LookTests)
#include "LookTests.moc"
