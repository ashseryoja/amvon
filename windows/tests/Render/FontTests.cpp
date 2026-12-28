#include "Design/Fonts.h"
#include "Render/Fontbook.h"
#include "Tests.h"
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QMap>
#include <QPainterPath>
#include <QRawFont>
#include <QTextLayout>
#include <cmath>

using namespace amvon;

class FontTests : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { Fonts::load(); }
    void namesOfFiles()
    {
        // The ones every Mac and every Windows has.
        for (const char *name : {"ArialMT", "Georgia", "Georgia-BoldItalic", "TimesNewRomanPSMT", "TimesNewRomanPS-ItalicMT", "Verdana-Bold", "CourierNewPSMT", "TrebuchetMS", "ComicSansMS-Bold", "Impact"}) {
            QVERIFY2(fontbook::isInstalled(QLatin1String(name)), name);
            QCOMPARE(fontbook::drawn(QLatin1String(name)).name, QLatin1String(name));
            QCOMPARE(fontbook::postScriptName(QLatin1String(name)), QLatin1String(name));
        }
        QCOMPARE(fontbook::postScriptName(QStringLiteral("Arial")), QStringLiteral("ArialMT"));
        QCOMPARE(fontbook::postScriptName(QStringLiteral("Georgia Bold Italic")), QStringLiteral("Georgia-BoldItalic"));
        QCOMPARE(fontbook::familyOf(QStringLiteral("TimesNewRomanPS-BoldMT")), QStringLiteral("Times New Roman"));
        QCOMPARE(fontbook::styleOf(QStringLiteral("Georgia-BoldItalic")), QStringLiteral("Bold Italic"));
        QStringList names;
        for (const auto &f : fontbook::faces(QStringLiteral("Georgia"))) names.append(f.name);
        QVERIFY(names.contains("Georgia") && names.contains("Georgia-Bold") && names.contains("Georgia-Italic"));
        QVERIFY(fontbook::families().contains("Georgia"));
    }
    void ourOwn()
    {
        // One file with every weight: each has a name of its own. The system may take the file apart as it likes, so a failure tells how it did.
        QStringList there;
        for (const auto &f : QFontDatabase::families()) if (f.contains(QLatin1String("nbounded"))) for (const auto &s : QFontDatabase::styles(f)) {
            QFont x(f); x.setStyleName(s); x.setPixelSize(20);
            const auto r = QRawFont::fromFont(x);
            there.append(QStringLiteral("%1 | %2 | %3 | %4 bytes of names, %5 of axes").arg(f, s).arg(QFontDatabase::weight(f, s)).arg(r.fontTable("name").size()).arg(r.fontTable("fvar").size()));
        }
        const QString all = QStringLiteral("\nThe system has:\n") + there.join(u'\n');
        QStringList names;
        for (const auto &f : fontbook::faces(QStringLiteral("Unbounded Variable"))) names.append(f.title + u'=' + f.name);
        QVERIFY2(names.join(u' ') == u"ExtraLight=UnboundedVariable-ExtraLight Light=UnboundedVariable-Light Regular=UnboundedVariable-Regular Medium=UnboundedVariable-Medium Bold=UnboundedVariable-Bold Black=UnboundedVariable-Black", qPrintable(names.join(u' ') + all));
        QCOMPARE(fontbook::families().filter(QStringLiteral("Unbounded Variable")), QStringList{QStringLiteral("Unbounded Variable")});
        QCOMPARE(fontbook::familyOf(QStringLiteral("UnboundedVariable-Black")), QStringLiteral("Unbounded Variable"));
        QCOMPARE(fontbook::withTraits(QStringLiteral("UnboundedVariable-Regular"), true, false), QStringLiteral("UnboundedVariable-Bold"));
        QVERIFY(fontbook::isInstalled(QStringLiteral("UnboundedVariable-Regular")) && fontbook::isBold(QStringLiteral("UnboundedVariable-Bold")) && !fontbook::isBold(QStringLiteral("UnboundedVariable-Regular")));
        // Every weight has its own letters, measured alone and in a line. As Core Text has them.
        const std::pair<const char *, double> widths[] = {{"ExtraLight", 748.5}, {"Light", 768.2}, {"Regular", 788.1}, {"Medium", 807.2}, {"Bold", 829.3}, {"Black", 851.7}};
        const QString words = QStringLiteral("The quick brown");
        QStringList wrong;
        for (const auto &[style, want] : widths) {
            const QString name = QStringLiteral("UnboundedVariable-") + QLatin1String(style);
            const auto r = fontbook::raw(name);
            double alone = 0;
            for (const auto &p : r.advancesForGlyphIndexes(r.glyphIndexesForString(words))) alone += p.x() * 80 / fontbook::designSize;
            QTextLayout l(words, fontbook::design(name));
            l.beginLayout(); auto line = l.createLine(); line.setLineWidth(1e6); l.endLayout();
            const double inLine = line.naturalTextWidth() * 80 / fontbook::designSize;
            if (std::abs(alone - want) > 1 || std::abs(inLine + 3.6 - want) > 1) wrong.append(QStringLiteral("%1: %2 alone, %3 in a line, not %4").arg(name).arg(alone).arg(inLine).arg(want));
        }
        QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(u'\n') + all));
    }
    void othersWithEveryWeight()
    {
        // Installed fonts of the same kind: every face is found by its name again and has letters of its own.
        int seen = 0;
        for (const char *family : {"Bahnschrift", "Segoe UI Variable", "Segoe UI Variable Text", "Segoe UI Variable Display", "Inter", "Inter Variable", "Skia", "Kefa III", "STIX Two Text", "PingFang SC"}) {
            const auto faces = fontbook::faces(QLatin1String(family));
            if (faces.isEmpty() || fontbook::drawn(faces.first().name).axes.isEmpty()) continue;
            ++seen;
            QStringList names, told, wrong;
            QMap<int, double> widths;
            for (const auto &f : faces) {
                const auto d = fontbook::drawn(f.name);
                const auto r = fontbook::raw(f.name);
                // Some fonts keep the width of every letter in all weights; then the strokes tell.
                double wide = r.pathForGlyph(r.glyphIndexesForString(QStringLiteral("I")).value(0)).boundingRect().width() * 10;
                for (const auto &p : r.advancesForGlyphIndexes(r.glyphIndexesForString(QStringLiteral("The quick brown fox")))) wide += p.x();
                told.append(QStringLiteral("%1=%2 (%3, %4)").arg(f.title, f.name).arg(d.weight).arg(qRound(wide)));
                if (names.contains(f.name)) wrong.append(f.name + QStringLiteral(" stands there twice"));
                names.append(f.name);
                if (!d.isExact || d.name != f.name || d.style != f.title || fontbook::styleOf(f.name) != f.title) wrong.append(f.name + QStringLiteral(" is taken for ") + d.name + u' ' + d.style);
                if (!d.isItalic && !f.title.contains(QLatin1String("Cond")) && !f.title.contains(QLatin1String("Ext")) && !f.title.contains(QLatin1String("Small")) && !f.title.contains(QLatin1String("Display"))) widths.insert(d.weight, wide);
            }
            qInfo("%s: %s", family, qPrintable(told.join(QStringLiteral(", "))));
            QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(u'\n')));
            QVERIFY2(widths.size() < 2 || std::abs(widths.last() - widths.first()) > 20, qPrintable(told.join(u'\n')));
        }
        // The name a Mac writes into files, and the one used elsewhere.
        if (fontbook::isInstalled(QStringLiteral("Skia"))) {
            QCOMPARE(fontbook::postScriptName(QStringLiteral("Skia-LightExtended")), QStringLiteral("Skia-Regular_Light-Extended"));
            QCOMPARE(fontbook::familyOf(QStringLiteral("Skia-Regular_Light-Extended")), QStringLiteral("Skia"));
        }
        if (seen == 0) QSKIP("no such font is installed here");
    }
    void changesOfTheListAreNoticed()
    {
        // A font added later is found, and what was known before stays right.
        const int before = fontbook::generation();
        QVERIFY(fontbook::isInstalled(QStringLiteral("Georgia-Bold")));
        Fonts::load();
        QVERIFY(fontbook::generation() > before);
        QVERIFY(fontbook::isInstalled(QStringLiteral("Georgia-Bold")) && fontbook::isInstalled(QStringLiteral("UnboundedVariable-Medium")));
    }
    void aNameNobodyHasIsFoundOutFast()
    {
        QElapsedTimer t;
        t.start();
        QVERIFY(!fontbook::isInstalled(QStringLiteral("Zzyzx-Bold")));
        const auto first = t.elapsed();
        t.restart();
        for (int i = 0; i < 100; ++i) QVERIFY(!fontbook::isInstalled(QStringLiteral("Zzyzx-%1").arg(i)));
        qInfo("%lld ms for the first unknown name, %lld ms for a hundred more", (long long)first, (long long)t.elapsed());
        QVERIFY(t.elapsed() < 1500);
    }
    void traits()
    {
        QCOMPARE(fontbook::withTraits(QStringLiteral("Georgia"), true, false), QStringLiteral("Georgia-Bold"));
        QCOMPARE(fontbook::withTraits(QStringLiteral("Georgia-BoldItalic"), true, false), QStringLiteral("Georgia-Bold"));
        QCOMPARE(fontbook::withTraits(QStringLiteral("TimesNewRomanPSMT"), true, true), QStringLiteral("TimesNewRomanPS-BoldItalicMT"));
        QCOMPARE(fontbook::withTraits(QStringLiteral("Impact"), false, true), QStringLiteral("Impact"));
        // Fonts of a Mac, wherever we are.
        QCOMPARE(fontbook::withTraits(QStringLiteral("HelveticaNeue-Light"), true, false), QStringLiteral("HelveticaNeue-Bold"));
        QCOMPARE(fontbook::withTraits(QStringLiteral("AvenirNext-Regular"), true, true), QStringLiteral("AvenirNext-BoldItalic"));
        QVERIFY(fontbook::isBold(QStringLiteral("AvenirNext-DemiBold")) && !fontbook::isBold(QStringLiteral("AvenirNext-Medium")));
        QCOMPARE(fontbook::familyOf(QStringLiteral("AvenirNext-DemiBold")), QStringLiteral("Avenir Next"));
        QVERIFY(fontbook::isBold(QStringLiteral("Nobody-ExtraBold")) && fontbook::isItalic(QStringLiteral("Nobody-LightItalic")) && !fontbook::isBold(QStringLiteral("Nobody")));
    }
    void missingOnesGetARelative()
    {
        for (const char *name : {"Nobody-BoldItalic", "SegoeUI-BoldItalic", "Calibri-Bold", "Garamond-Bold"}) {
            const auto d = fontbook::drawn(QLatin1String(name));
            QVERIFY2(!d.family.isEmpty() && d.weight >= 600, name);
            QVERIFY(!QByteArray(name).contains("Italic") || d.isItalic || d.slant > 0);
        }
        QVERIFY(!fontbook::isInstalled(QStringLiteral("Nobody-BoldItalic")));
        QCOMPARE(fontbook::postScriptName(QStringLiteral("Nobody Bold")), QStringLiteral("Nobody Bold"));
    }
    void lettersOfOtherLanguages()
    {
        for (const char32_t c : {U'բ', U'ж', U'ა', U'ב', U'ع', U'中', U'あ', U'한', U'→', U'✓', U'₽', U'❤'}) {
            const auto f = fontbook::fontFor(QStringLiteral("Georgia-Bold"), c);
            QVERIFY2(!f.isEmpty() && fontbook::raw(f).supportsCharacter(uint(c)), qPrintable(QString::fromUcs4(&c, 1)));
        }
        const auto face = fontbook::fontFor(QStringLiteral("Georgia"), U'😀', true);
        QVERIFY(face.contains("Emoji"));
        QCOMPARE(fontbook::fontFor(QStringLiteral("Georgia"), U'a'), QStringLiteral("Georgia"));
    }
};
AMVON_TEST(FontTests)
#include "FontTests.moc"
