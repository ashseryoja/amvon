#include "Design/Fonts.h"
#include "Golden.h"
#include "Render/Fontbook.h"
#include "Tests.h"
#include <QPainter>
#include <QTextBoundaryFinder>

using namespace amvon;
using namespace amvon::tests;

class LayoutTests : public QObject {
    Q_OBJECT
    static QString fontOf(const QJsonObject &o) { return RichText::display(element(o)).styleAt(0).character.font; }
    static ProElement element(const QJsonObject &o) { return ProElement(WireMessage::parse(QByteArray::fromBase64(o["raw"].toString().toLatin1())).value()); }
private slots:
    void initTestCase() { Fonts::load(); }
    void asOnTheMac_data()
    {
        QTest::addColumn<QJsonObject>("o");
        for (const auto &v : QJsonDocument::fromJson(file(tests::data("golden/layouts.json"))).array()) QTest::newRow(qPrintable(v.toObject()["name"].toString())) << v.toObject();
    }
    void asOnTheMac()
    {
        QFETCH(QJsonObject, o);
        const TextLayout l(element(o));
        // The font that comes with the program is there or something is wrong.
        for (const auto &r : l.text.runs) if (r.style.character.font.startsWith(QLatin1String("Unbounded"))) QVERIFY(fontbook::isInstalled(r.style.character.font));
        for (const auto &r : l.text.runs) if (!fontbook::isInstalled(r.style.character.font)) QSKIP("needs a font this computer does not have");
        QCOMPARE(l.text.text, o["text"].toString());
        const auto lent = o["lent"].toObject();
        for (auto i = lent.begin(); i != lent.end(); ++i) {
            const auto c = i.key().toUcs4();
            const auto ours = fontbook::fontFor(l.text.styleAt(int(l.text.text.indexOf(i.key()))).character.font, c.value(0), c.contains(0xFE0F));
            if (ours != i.value().toString()) QSKIP(qPrintable(QStringLiteral("letters come from %1 here, from %2 on the Mac").arg(ours, i.value().toString())));
        }
        const auto lines = l.lines();
        const auto want = o["lines"].toArray();
        const auto show = [](const QString &t, int from, int n) { return t.mid(from, n).replace(u'\n', u'¶'); };
        QStringList ours, theirs;
        for (const auto &x : lines) if (x.length) ours.append(show(l.text.text, x.from, x.length));
        for (const auto &x : want) theirs.append(show(l.text.text, x.toArray()[0].toInt(), x.toArray()[1].toInt()));
        QCOMPARE(ours.join(u'|'), theirs.join(u'|'));
        const double size = l.text.biggest(), tall = qMax(size, o["height"].toDouble());
        const auto near = [&](double a, double b, double off, const char *what, int n) { return std::abs(a - b) <= off ? QString() : QStringLiteral("%1 of line %2: %3, not %4").arg(QLatin1String(what)).arg(n).arg(a).arg(b); };
        QCOMPARE(near(l.scale * 1000, o["scale"].toDouble(), 2, "scale", 0), QString());
        QCOMPARE(near(l.height, o["height"].toDouble(), 0.01 * tall, "height", 0), QString());
        QCOMPARE(near(l.top, o["top"].toDouble(), 0.01 * tall, "top", 0), QString());
        // Every piece the Mac puts down stands on one of our lines, and the first of them where ours starts.
        const auto drawn = o["drawn"].toArray();
        QHash<int, double> first;
        for (const auto &v : drawn) {
            const auto a = v.toArray();
            int best = -1;
            for (int i = 0; i < lines.size(); ++i) if (std::abs(lines[i].baseline - l.top - a[1].toDouble()) <= 0.01 * size + 0.02) best = i;
            const double up = l.text.runs.size() > 1 ? 1 : 0;
            if (best < 0 && up == 0) QFAIL(qPrintable(QStringLiteral("nothing stands at %1, ours at %2").arg(a[1].toDouble()).arg(lines.value(0).baseline - l.top)));
            if (best >= 0) first[best] = first.contains(best) ? qMin(first[best], a[0].toDouble()) : a[0].toDouble();
        }
        for (int i = 0, n = 0; i < lines.size(); ++i) if (lines[i].length && n < want.size()) { const auto w = want[n++].toArray(); if (first.contains(i) && !l.text.text.contains(u'\t')) QCOMPARE(near(lines[i].rect.x() - l.area.x(), qMax(0.0, first[i]), 0.01 * size, "start", i), QString()); QCOMPARE(near(lines[i].rect.width(), w[4].toDouble(), 0.01 * qMax(size, w[4].toDouble()), "width", i), QString()); }
    }
    void placesOfLetters()
    {
        // Where the cursor stands, a click puts it back.
        TextStyle st;
        st.character.font = QStringLiteral("Georgia"); st.character.size = 60; st.paragraph.alignment = ProElement::Alignment::Center;
        for (const QString &words : {QStringLiteral("office\nof two words and more of them"), QStringLiteral("Съешь ещё"), QStringLiteral("\n\nabc\n"), QStringLiteral("e\u0301a \U0001F600 b"), QStringLiteral("a\tb")}) {
            const TextLayout l(RichText(words, st), 420);
            QTextBoundaryFinder f(QTextBoundaryFinder::Grapheme, words);
            double y = -1;
            for (qsizetype i = 0; i >= 0; i = f.toNextBoundary()) {
                const auto c = l.cursorAt(int(i));
                QVERIFY(c.height() > 50);
                QVERIFY2(c.y() >= y, qPrintable(words));
                y = c.y();
                QCOMPARE(l.positionAt(c.center()), int(i));
            }
            const auto all = l.selection(0, l.text.length());
            QVERIFY(!all.isEmpty());
            for (const auto &r : all) QVERIFY(r.left() >= -0.01 && r.right() <= 440);
        }
        const TextLayout l(RichText(QStringLiteral("ab\ncd"), st), 420);
        QCOMPARE(l.lines().size(), 2);
        QCOMPARE(l.selection(1, 3).size(), 2);
        QVERIFY(l.positionAt({-100, -100}) == 0 && l.positionAt({1000, 1000}) == 5);
        QCOMPARE(TextLayout(RichText(), 100).height, 0.0);
    }
    void stencils()
    {
        // Letters with a fill of their own are in its stencil and nowhere else.
        TextStyle plain, cut;
        plain.character.font = cut.character.font = QStringLiteral("Arial-BoldMT"); plain.character.size = cut.character.size = 60;
        cut.character.fill = TextFill{TextFill::Kind::CutOut, {}, false, {}};
        RichText t(QStringLiteral("H"), cut);
        t.append(RichText(QStringLiteral("H"), plain));
        const TextLayout l(t, 200);
        const auto ink = [&](auto draw) { QImage i(200, 80, QImage::Format_ARGB32_Premultiplied); i.fill(Qt::transparent); QPainter p(&i); draw(&p); p.end(); int left = 0, right = 0; for (int y = 0; y < 80; ++y) for (int x = 0; x < 200; ++x) (x < 43 ? left : right) += qAlpha(i.pixel(x, y)) > 128; return std::pair(left, right); };
        const auto [sl, sr] = ink([&](QPainter *p) { l.drawStencil(p, *cut.character.fill); });
        const auto [rl, rr] = ink([&](QPainter *p) { l.drawRest(p); });
        QVERIFY(sl > 300 && sr == 0);
        QVERIFY(rl == 0 && rr > 300);
    }
};
AMVON_TEST(LayoutTests)
#include "LayoutTests.moc"
