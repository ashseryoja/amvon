#include "Slides.h"
#include "Core/DayTime.h"
#include "Core/SlideActions.h"
#include "Design/Fonts.h"
#include "Render/Fields.h"
#include "Render/FrameRenderer.h"
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>

using namespace amvon;
using namespace amvon::tests;

/// The other side of the fields, as a page has it.
class FieldPage : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariant slide MEMBER slide NOTIFY changed)
    Q_PROPERTY(QString box MEMBER box NOTIFY changed)
    Q_PROPERTY(QVariantMap fit READ fit NOTIFY changed)
    Q_PROPERTY(QVariant media MEMBER media NOTIFY changed)
    Q_PROPERTY(QVariantList boxes READ boxes NOTIFY changed)
public:
    QVariant slide, media;
    QString box;
    TextFit text;
    double shown = 0;
    bool fits = true;
    QStringList choices;
    QVariantMap fit() const { auto m = textfit::map(text); m[QStringLiteral("shown")] = shown; m[QStringLiteral("fits")] = fits; return m; }
    Q_INVOKABLE void take(const QVariantMap &c) { textfit::take(text, c); emit changed(); }
    Q_INVOKABLE void choose(const QString &c) { choices.append(c); }
    QVariantList boxes() const
    {
        QVariantList l;
        if (slide.isValid()) for (const auto &e : slide.value<ProSlide>().elements()) { const auto f = e.frame(); l.append(QVariantMap{{"id", e.id()}, {"name", e.name()}, {"x", f.x}, {"y", f.y}, {"width", f.width}, {"height", f.height}, {"rotation", e.rotation()}}); }
        return l;
    }
    Q_INVOKABLE void move(const QString &id, const QRectF &f)
    {
        auto s = slide.value<ProSlide>(); auto l = s.elements();
        for (auto &e : l) if (e.id() == id) e.setFrame({f.x(), f.y(), f.width(), f.height()});
        s.setElements(l); slide = QVariant::fromValue(s); emit changed();
    }
    ProRect frame(int i) const { return slide.value<ProSlide>().elements()[i].frame(); }
signals:
    void changed();
};

class FieldTests : public QObject {
    Q_OBJECT
    std::unique_ptr<QQmlEngine> engine;
    std::unique_ptr<FrameRenderer> frames;
    std::unique_ptr<QQuickItem> item;
    FieldPage page;
    QQuickItem *load(const QByteArray &body, const QSize &size)
    {
        item.reset();
        frames = std::make_unique<FrameRenderer>(size);
        if (!frames->isReady()) return nullptr;
        engine = std::make_unique<QQmlEngine>();
        engine->addImageProvider(QStringLiteral("symbol"), new SymbolProvider);
        engine->rootContext()->setContextProperty(QStringLiteral("page"), &page);
        QQmlComponent c(engine.get());
        c.setData("import QtQuick\nimport Amvon.Design\nimport Amvon.Render\n" + body, {});
        item.reset(qobject_cast<QQuickItem *>(c.create()));
        if (!item) { qWarning("%s", qPrintable(c.errorString())); return nullptr; }
        item->setParentItem(frames->root());
        look();
        return item.get();
    }
    QImage look(const char *name = nullptr)
    {
        auto i = frames->image(steadySeconds());
        if (const auto to = qEnvironmentVariable("AMVON_WRITTEN"); name && !to.isEmpty()) { QTest::qWait(60); i = frames->image(steadySeconds()); i.save(to + u'/' + QLatin1String(name) + QStringLiteral(".png")); }
        return i;
    }
    void drag(const QPointF &from, const QPointF &to, int steps = 5)
    {
        auto *w = frames->window();
        QTest::mousePress(w, Qt::LeftButton, {}, from.toPoint());
        for (int n = 1; n <= steps; ++n) QTest::mouseMove(w, (from + (to - from) * n / steps).toPoint());
        QTest::mouseRelease(w, Qt::LeftButton, {}, to.toPoint());
        look();
    }
    static QQuickItem *named(QQuickItem *in, const QString &name)
    {
        if (!in->isVisible()) return nullptr;
        if (const auto *a = qobject_cast<QObject *>(in); a && in->property("label").toString() == name) return in;
        for (auto *c : in->childItems()) if (auto *f = named(c, name)) return f;
        return nullptr;
    }
    static QPointF middle(QQuickItem *i) { return i->mapToScene({i->width() / 2, i->height() / 2}); }
private slots:
    void initTestCase() { Fonts::load(); }
    void cleanup() { item.reset(); engine.reset(); frames.reset(); }

    void limitsAreRead()
    {
        TextFit f;
        textfit::take(f, {{QStringLiteral("fills"), true}});
        QVERIFY(f.fills && !f.smallest && !f.largest);
        textfit::take(f, {{QStringLiteral("largest"), 90}});
        textfit::take(f, {{QStringLiteral("smallest"), 120}});
        QCOMPARE(*f.largest, 120); QCOMPARE(*f.smallest, 120); // they never cross
        textfit::take(f, {{QStringLiteral("smallest"), QVariant::fromValue(nullptr)}});
        QVERIFY(!f.smallest);
        textfit::take(f, {{QStringLiteral("largest"), 99999}});
        QCOMPARE(*f.largest, 2000);
        f.isEven = false;
        textfit::take(f, {{QStringLiteral("size"), 44.5}});
        QVERIFY(!f.fills && f.isEven); QCOMPARE(f.size, 44.5);
        const auto e = textBox(QStringLiteral("Main"), words(QStringLiteral("Far too many words for such a small box"), QStringLiteral("Helvetica"), 300), {0, 0, 400, 300});
        const auto m = textfit::map(e);
        QCOMPARE(m[QStringLiteral("fits")].toBool(), false); QCOMPARE(m[QStringLiteral("shown")].toDouble(), 300); QVERIFY(m[QStringLiteral("smallest")].isNull());
    }
    void sizeIsChosen()
    {
        page.text = {}; page.shown = 0; page.fits = true;
        auto *root = load("Item { width: 260; height: 140; TextFitFields { x: 16; y: 16; width: 228; fit: page.fit; onTaken: c => page.take(c) } }", {260, 140});
        if (!root) QSKIP("No graphics device");
        look("fit fixed");
        auto *w = frames->window();
        auto *size = named(root, QStringLiteral("Text size"));
        QVERIFY(size);
        // The slider first, then the number beside it.
        const auto s = size->mapToScene({0, size->height() / 2});
        drag(s + QPointF(6, 0), s + QPointF(size->width() / 2, 0));
        QVERIFY2(std::abs(page.text.size - 155) < 6, qPrintable(QString::number(page.text.size)));
        QTest::mouseClick(w, Qt::LeftButton, {}, QPoint(190, 74));
        for (const char c : QByteArray("72")) QTest::keyClick(w, c);
        QTest::keyClick(w, Qt::Key_Return);
        QCOMPARE(page.text.size, 72);
        QTest::mouseClick(w, Qt::LeftButton, {}, QPoint(190, 74));
        QTest::keyClick(w, Qt::Key_Up);
        QTest::keyClick(w, Qt::Key_Down, Qt::ShiftModifier);
        QCOMPARE(page.text.size, 63);
        // "Fill the box": both limits open.
        QTest::mouseClick(w, Qt::LeftButton, {}, QPoint(150, 32));
        QVERIFY(page.text.fills);
        page.shown = 57.4; emit page.changed();
        look("fit open");
        auto *low = named(root, QStringLiteral("Smallest size")), *line = root->childItems().first()->childItems()[2];
        QVERIFY(low && line);
        const double y = line->mapToScene({0, 9}).y(), left = line->mapToScene({6, 0}).x(), right = line->mapToScene({line->width() - 6, 0}).x();
        drag({left, y}, {left + (right - left) * 40 / 290, y});
        QVERIFY2(page.text.smallest && std::abs(*page.text.smallest - 50) <= 2, qPrintable(QString::number(page.text.smallest.value_or(0))));
        QVERIFY(!page.text.largest);
        drag({right, y}, {left + (right - left) * 110 / 290, y});
        QVERIFY(page.text.largest && std::abs(*page.text.largest - 120) <= 2);
        look("fit both");
        // Pulled past the other one it takes that along; back at the end there is no limit.
        drag({left + (right - left) * 110 / 290, y}, {left, y});
        QCOMPARE(*page.text.largest, 10);
        QCOMPARE(*page.text.smallest, 10);
        page.fits = false; emit page.changed();
        look("fit tight");
    }
    void boxesAreDragged()
    {
        auto turned = colorBox({1200, 600, 400, 200}, blue, QStringLiteral("Turned"));
        turned.setRotation(30);
        page.slide = QVariant::fromValue(makeSlide({textBox(QStringLiteral("Main"), words(QStringLiteral("Morning light")), {200, 100, 960, 400}), turned}, ProColor(0.1, 0.12, 0.2)));
        page.box.clear();
        auto *root = load("Item { width: 520; height: 300; BoxCanvas { x: 20; y: 15; width: 480; canvas: Qt.size(1920, 1080); boxes: page.boxes; selected: page.box; onPicked: id => page.box = id; onMoved: (id, f) => page.move(id, f); SlideThumbnail { anchors.fill: parent; slide: page.slide } } }", {520, 300});
        if (!root) QSKIP("No graphics device");
        QCOMPARE(root->childItems().first()->height(), 270);
        const auto all = page.slide.value<ProSlide>().elements();
        // A quarter of a slide's point to a pixel. A click only chooses.
        QTest::mouseClick(frames->window(), Qt::LeftButton, {}, QPoint(20 + 100, 15 + 50));
        QCOMPARE(page.box, all[0].id()); QCOMPARE(page.frame(0), (ProRect{200, 100, 960, 400}));
        look("boxes");
        drag({120, 65}, {170, 85});
        QCOMPARE(page.frame(0), (ProRect{400, 180, 960, 400}));
        // Near the middle it goes to the middle.
        drag({170, 85}, {191, 125});
        QCOMPARE(page.frame(0), (ProRect{480, 340, 960, 400}));
        // Its corner.
        const auto f = page.frame(0);
        drag({20 + (f.x + f.width) / 4, 15 + (f.y + f.height) / 4}, {20 + (f.x + f.width) / 4 - 40, 15 + (f.y + f.height) / 4 + 10});
        QCOMPARE(page.frame(0), (ProRect{480, 340, 800, 440}));
        // The turned one goes where the hand goes, not along its own sides.
        drag({20 + 1550 / 4.0, 15 + 700 / 4.0}, {20 + 1550 / 4.0, 15 + 700 / 4.0 - 50});
        QCOMPARE(page.box, all[1].id());
        QCOMPARE(page.frame(1), (ProRect{1200, 400, 400, 200}));
        look("boxes turned");
        QTest::keyClick(frames->window(), Qt::Key_Left);
        QTest::keyClick(frames->window(), Qt::Key_Down, Qt::ShiftModifier);
        QCOMPARE(page.frame(1), (ProRect{1199, 410, 400, 200}));
        QTest::mouseClick(frames->window(), Qt::LeftButton, {}, QPoint(25, 280));
        QCOMPARE(page.box, QString());
    }
    void mediaChoices()
    {
        MediaItem v(QStringLiteral("A"), QStringLiteral("/a.mov"), MediaItem::Kind::Video);
        const auto titles = [](const QVariantList &l) { QStringList t; for (const auto &r : l) { const auto m = r.toMap(); t.append((m[QStringLiteral("isHeader")].toBool() ? u'#' : m[QStringLiteral("checked")].toBool() ? u'*' : u' ') + m[QStringLiteral("title")].toString()); } return t; };
        QCOMPARE(titles(MediaChoices::rows(v, true)), (QStringList{QStringLiteral("#Size on screen"), QStringLiteral("*Scale to fill"), QStringLiteral(" Scale to fit"), QStringLiteral(" Stretch to fill"), QStringLiteral(" Fit, blurred edges"),
            QStringLiteral("#Playback"), QStringLiteral("*Loop endlessly"), QStringLiteral(" Play once and hold"), QStringLiteral(" Play once and clear"), QStringLiteral(" Play the next one")}));
        MediaChoices::apply(QStringLiteral("size:fitWithBlur"), v);
        MediaChoices::apply(QStringLiteral("end:clear"), v);
        QCOMPARE(v.scaling, MediaScaling::FitWithBlur);
        QCOMPARE(mediaEnd(v), MediaEnd::Clear);
        // Nothing follows on a slide.
        MediaChoices::apply(QStringLiteral("end:next"), v, false);
        QCOMPARE(mediaEnd(v), MediaEnd::Clear);
        MediaChoices::apply(QStringLiteral("end:loop"), v);
        v.editSettings([](MediaOptions &o) { o.loopCount = 3; });
        QCOMPARE(titles(MediaChoices::rows(v, false)).mid(5), (QStringList{QStringLiteral("#Playback"), QStringLiteral(" Loop endlessly"), QStringLiteral(" Play once and hold"), QStringLiteral(" Play once and clear"), QStringLiteral("*Loop 3 times")}));
        MediaItem i(QStringLiteral("B"), QStringLiteral("/b.png"), MediaItem::Kind::Image), a(QStringLiteral("C"), QStringLiteral("/c.mp3"), MediaItem::Kind::Audio);
        QCOMPARE(MediaChoices::rows(i, false).size(), 5);
        QCOMPARE(titles(MediaChoices::rows(i, true)).mid(5), (QStringList{QStringLiteral("#Time on screen"), QStringLiteral("*Stay on screen"), QStringLiteral(" Next one after 10 s")}));
        QCOMPARE(titles(MediaChoices::rows(a, true)).first(), QStringLiteral("#Playback"));
    }
    void mediaMenu()
    {
        page.media = QVariant::fromValue(MediaItem(QStringLiteral("A"), QStringLiteral("/a.mov"), MediaItem::Kind::Video));
        page.choices.clear();
        auto *root = load("Item { id: root; width: 300; height: 400; property alias menu: menu; DSMenu { id: menu; MediaChoiceMenu { menu: menu; item: page.media; onPicked: c => page.choose(c) } DSMenuSeparator {} DSMenuItem { text: \"Remove\"; symbol: \"trash\" } } }", {300, 400});
        if (!root) QSKIP("No graphics device");
        auto *menu = root->property("menu").value<QObject *>();
        QCOMPARE(menu->property("count").toInt(), 12);
        QMetaObject::invokeMethod(menu, "popup", Q_ARG(QQuickItem *, root), Q_ARG(double, 20), Q_ARG(double, 10));
        QTest::qWait(250);
        look("media menu");
        QTest::mouseClick(frames->window(), Qt::LeftButton, {}, QPoint(100, 10 + 5 + 24 + 28 + 14));
        QCOMPARE(page.choices, QStringList{QStringLiteral("size:fit")});
        // Another kind of media has other rows.
        page.media = QVariant::fromValue(MediaItem(QStringLiteral("C"), QStringLiteral("/c.mp3"), MediaItem::Kind::Audio));
        emit page.changed();
        QCoreApplication::processEvents();
        QCOMPARE(menu->property("count").toInt(), 6);
    }
};
AMVON_TEST(FieldTests)
#include "FieldTests.moc"
