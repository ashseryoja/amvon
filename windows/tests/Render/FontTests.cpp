#include "Design/Fonts.h"
#include "Render/Fontbook.h"
#include "Tests.h"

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
        const auto width = [](const char *name) { const auto r = fontbook::raw(QLatin1String(name)); return r.advancesForGlyphIndexes(r.glyphIndexesForString(QStringLiteral("m")))[0].x(); };
        QVERIFY(width("UnboundedVariable-Bold") > width("UnboundedVariable-Light"));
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
