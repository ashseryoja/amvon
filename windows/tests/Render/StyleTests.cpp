#include "Golden.h"
#include "Tests.h"
#include "Render/ElementStyle.h"
#include "Render/EmptySlide.h"

using namespace amvon;
using namespace amvon::tests;

class StyleTests : public QObject {
    Q_OBJECT
    static ProElement element(const QJsonObject &o, const char *key) { return ProElement(WireMessage::parse(QByteArray::fromBase64(o[QLatin1String(key)].toString().toLatin1())).value()); }
    /// The stored attributes without the RTF, which the two write in their own ways, written out to be compared.
    static QString attributes(const ProElement &e)
    {
        std::function<QString(const WireMessage &, int)> write = [&](const WireMessage &m, int depth) {
            QStringList l;
            for (const auto &f : m.fields) {
                WireMessage one;
                one.fields.append(f);
                const auto inner = depth < 6 ? one.message(f.number) : std::nullopt;
                l.append(QString::number(f.number) + u':' + (inner && inner->encoded().size() && !inner->fields.isEmpty() ? u'{' + write(*inner, depth + 1) + u'}' : QString::fromLatin1(one.encoded().toHex())));
            }
            l.sort();
            return l.join(u' ');
        };
        auto a = e;
        a.raw.edit({1, 13}, [](WireMessage &m) { m.remove(5); });
        return write(a.raw.at({1, 13}).value_or(WireMessage()), 0);
    }
private slots:
    void asOnTheMac_data()
    {
        QTest::addColumn<QJsonObject>("o");
        for (const auto &v : QJsonDocument::fromJson(file(tests::data("golden/styles.json"))).array()) QTest::newRow(qPrintable(v.toObject()["name"].toString())) << v.toObject();
    }
    void asOnTheMac()
    {
        QFETCH(QJsonObject, o);
        const auto e = element(o, "element");
        const auto styled = RichText::styled(e);
        QCOMPARE(styled.text, o["styled"].toObject()["text"].toString());
        QCOMPARE(difference(dump(styled), normal(o["styled"].toObject())), QString());
        // The Mac app leaves the lines alone in these two, because it cannot read its own pattern for them. Here they do what they say.
        const bool isBroken = e.lineTransform() == ProElement::LineTransform::SingleLine || e.lineTransform() == ProElement::LineTransform::ReplaceReturns;
        const auto shown = RichText::display(e);
        if (isBroken) QCOMPARE(shown.text, QStringLiteral("One two three four  é😀x")); else {
        QCOMPARE(shown.text, o["display"].toObject()["text"].toString());
        QCOMPARE(difference(dump(shown), normal(o["display"].toObject())), QString());
        }
        const auto base = RichText::baseStyle(e);
        QCOMPARE(difference(dump(RichText(QStringLiteral("x"), base)), normal(o["base"].toObject())), QString());
        ProElement again(QStringLiteral("again"), ProRect(0, 0, 100, 100));
        styled.store(again, base);
        QCOMPARE(attributes(again), attributes(element(o, "stored")));
        // And back: what is written is read the same.
        QCOMPARE(difference(dump(RichText::styled(again)), dump(styled)), QString());
    }
    void aNewSlideLooksLikeItsNeighbour()
    {
        ProSlide s(ProSize{1280, 720});
        TextStyle big;
        big.character.size = 77;
        big.character.color = ProColor(1, 0.5, 0);
        ProElement words(QStringLiteral("Main"), {10, 20, 300, 200}, QByteArray()), shape(QStringLiteral("Shape"), {0, 0, 50, 50});
        words.raw.setInt(4, 2);
        RichText(QStringLiteral("Morning"), big).store(words, big);
        s.setElements({shape, words});
        s.setDrawsBackground(true);
        s.setBackground(ProColor(0, 0, 0.5));
        s.setNotesRTF(RichText(QStringLiteral("quietly"), big).rtf());
        setTransition(s, Transition{Transition::Kind::Dissolve, 2});
        const auto n = emptySlide(s, ProSize{1920, 1080});
        QCOMPARE(n.size().width, 1280.0);
        QCOMPARE(n.elements().size(), 1);
        const auto e = n.elements().first();
        QCOMPARE(RichText::plain(e), QString());
        QCOMPARE(RichText::baseStyle(e).character.size, 77.0);
        QCOMPARE(RichText::baseStyle(e).character.color, big.character.color);
        QCOMPARE(e.frame().width, 300.0);
        QVERIFY(n.drawsBackground() && !n.notesRTF() && !transition(n));
        // Alone, or beside a slide without words, it has a box to type in.
        for (const auto &beside : {std::optional<ProSlide>(), std::optional<ProSlide>(ProSlide(ProSize{800, 600}))}) {
            const auto m = emptySlide(beside, ProSize{1920, 1080});
            QCOMPARE(m.size().width, beside ? 800.0 : 1920.0);
            QCOMPARE(m.elements().size(), 1);
            QVERIFY(isTextBox(m.elements().first()));
            QCOMPARE(RichText::baseStyle(m.elements().first()).character.size, beside ? 44.0 : 80.0);
        }
    }
    void linesOfOneObjectBecomeOne()
    {
        ProElement e(QStringLiteral("a"), ProRect(0, 0, 10, 10), RichText(QStringLiteral("a\nb"), TextStyle()).rtf());
        e.setLineTransform(ProElement::LineTransform::ReplaceReturns); setLineDelimiter(e, QStringLiteral(" \\1 / "));
        QCOMPARE(RichText::display(e).text, QStringLiteral("a \\1 / b"));
        // Words of others put into the object take its capitals.
        e.setLineTransform(ProElement::LineTransform::None); e.setCapitalization(ProElement::Capitalization::AllCaps);
        const RichText other(QStringLiteral("other"), TextStyle());
        QCOMPARE(RichText::display(e).text, QStringLiteral("a\nb")); QCOMPARE(RichText::display(e, &other).text, QStringLiteral("OTHER"));
    }
    void markers()
    {
        const auto m = [](const char *f, int n) { return RichText::marker({QLatin1String(f), 1}, n); };
        QCOMPARE(m("{lower-alpha}", 26) + m("{lower-alpha}", 27) + m("{upper-alpha}", 52), QStringLiteral("zaZ"));
        QCOMPARE(m("{upper-roman}", 1994) + u' ' + m("{lower-roman}", 3999), QStringLiteral("MCMXCIV mmmcmxcix"));
        QCOMPARE(m("<{decimal}>", 7) + m("{nothing}", 7) + m("-", 3), QStringLiteral("<7>7-"));
        QCOMPARE(m("{hyphen}", 1), QString(QChar(0x2043)));
    }
};
AMVON_TEST(StyleTests)
#include "StyleTests.moc"
