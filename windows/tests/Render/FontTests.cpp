#include "Design/Fonts.h"
#include "Render/Fontbook.h"
#include "Tests.h"
#include <QElapsedTimer>
#include <QFontDatabase>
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
        // One file with every weight: each has a name of its own.
        QVERIFY(fontbook::isInstalled(QStringLiteral("UnboundedVariable-Regular")));
        const auto bold = fontbook::drawn(QStringLiteral("UnboundedVariable-Bold")), light = fontbook::drawn(QStringLiteral("UnboundedVariable-Light"));
        QVERIFY(bold.isExact && light.isExact);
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
        QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(u'\n') + QStringLiteral("\nstyles: ") + QFontDatabase::styles(bold.family).join(u'|')));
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
