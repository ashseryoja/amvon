#include "Golden.h"
#include "Render/SlideRenderer.h"
#include "Tests.h"
#include <QMimeData>

using namespace amvon;
using namespace amvon::tests;

class ThemeTests : public QObject {
    Q_OBJECT
    static WireMessage raw(const QJsonValue &v) { return WireMessage::parse(QByteArray::fromBase64(v.toString().toLatin1())).value(); }
    /// The object without its RTF, field by field in order of numbers.
    static QString plain(const WireMessage &m)
    {
        std::function<QString(const WireMessage &, int)> write = [&](const WireMessage &m, int depth) {
            QStringList l;
            for (const auto &f : m.fields) {
                WireMessage one;
                one.fields.append(f);
                const auto inner = f.value.type == WireMessage::Value::Bytes && depth < 7 ? one.message(f.number) : std::nullopt;
                l.append(QString::number(f.number) + u':' + (inner && !inner->fields.isEmpty() ? u'{' + write(*inner, depth + 1) + u'}' : f.value.type == WireMessage::Value::Bytes ? QString::fromLatin1(f.value.bytes.toHex()) : QString::fromLatin1(one.encoded().toHex())));
            }
            l.sort();
            return l.join(u' ');
        };
        auto o = m;
        if (o.at({1, 13})) o.edit({1, 13}, [](WireMessage &t) { t.remove(5); });
        // An effect written anew gets an identifier of its own every time.
        for (const int build : {2, 3}) if (o.at({build, 5, 3, 1})) o.edit({build, 5, 3}, [](WireMessage &t) { t.remove(1); });
        return write(o, 0);
    }
    static void compare(const ProElement &e, const QJsonObject &want)
    {
        const QString a = plain(e.raw), b = plain(raw(want["raw"]));
        qsizetype at = 0;
        while (at < qMin(a.size(), b.size()) && a[at] == b[at]) ++at;
        QCOMPARE(a.mid(qMax(0, at - 60), 160), b.mid(qMax(0, at - 60), 160));
        QCOMPARE(a, b);
        QCOMPARE(difference(dump(RichText::styled(e)), normal(want["text"].toObject())), QString());
    }
    static void compare(const ProSlide &s, const QJsonObject &want, const char *what)
    {
        const auto l = s.elements();
        const auto w = want["elements"].toArray();
        QCOMPARE(s.size().width, want["size"].toArray()[0].toDouble());
        QCOMPARE(l.size(), w.size());
        for (int i = 0; i < l.size(); ++i) { compare(l[i], w[i].toObject()); if (QTest::currentTestFailed()) { qWarning("%s, object %d", what, i); return; } }
        QStringList order;
        for (const auto &v : want["order"].toArray()) order.append(v.toString());
        QCOMPARE(buildOrder(s), order);
    }
    static ProElement box(const QString &name, const QString &text) { TextStyle s; s.character.font = QStringLiteral("Georgia"); return ProElement(name, ProRect(0, 0, 100, 100), RichText(text, s).rtf()); }
private slots:
    void asOnTheMac_data()
    {
        QTest::addColumn<QJsonObject>("o");
        for (const auto &v : QJsonDocument::fromJson(file(tests::data("golden/themes.json"))).array()) QTest::newRow(qPrintable(v.toObject()["name"].toString())) << v.toObject();
    }
    void asOnTheMac()
    {
        QFETCH(QJsonObject, o);
        if (o.contains("apply")) {
            const ProSlide theme(raw(o["theme"])), slide(raw(o["slide"]));
            compare(theming::apply(theme, slide), o["apply"].toObject(), "apply");
            compare(theming::fit(theme, slide), o["fit"].toObject(), "fit");
            compare(theming::scripture(theme, slide), o["scripture"].toObject(), "scripture");
        } else if (o.contains("element")) {
            const ProElement e(raw(o["element"]));
            const TextFit f(e);
            const auto number = [](const std::optional<double> &v) { return v ? QJsonValue(*v) : QJsonValue(); };
            QCOMPARE(f.fills, o["fills"].toBool()); QCOMPARE(f.size, o["size"].toDouble()); QCOMPARE(f.isEven, o["isEven"].toBool());
            QCOMPARE(number(f.smallest), o["smallest"]); QCOMPARE(number(f.largest), o["largest"]);
            const std::function<void(TextFit &)> changes[] = {[](TextFit &x) { x.size = 90; x.fills = false; }, [](TextFit &x) { x.fills = true; x.setLargest(50); }, [](TextFit &x) { x.fills = true; x.setSmallest(70); }, [](TextFit &x) { x.fills = true; x.setLargest({}); x.setSmallest({}); }, [](TextFit &x) { x.isEven = true; }};
            for (int i = 0; i < 5; ++i) { auto x = e; TextFit::edit(x, changes[i]); compare(x, o["after"].toArray()[i].toObject()); if (QTest::currentTestFailed()) { qWarning("change %d", i); return; } }
        } else {
            const ProSlide look(raw(o["theme"]));
            for (const bool across : {false, true}) {
                const auto f = theming::excess(look, across);
                QVERIFY(f);
                const auto texts = o["texts"].toArray(), want = o[across ? "across" : "excess"].toArray();
                for (int i = 0; i < texts.size(); ++i) {
                    QStringList l;
                    for (const auto &t : texts[i].toArray()) l.append(t.toString());
                    const double got = f(l), w = want[i].toDouble();
                    QVERIFY2(std::abs(got - w) <= 0.01 * w, qPrintable(QStringLiteral("%1: %2, not %3").arg(i).arg(got).arg(w)));
                }
            }
        }
    }
    void nothingInTheSlideItselfChanges()
    {
        ProSlide theme(ProSize{1920, 1080}), slide(ProSize{1920, 1080});
        theme.setElements({box("A", "x")}); slide.setElements({box("A", "words")});
        const auto before = slide.raw.encoded();
        theming::apply(theme, slide);
        QCOMPARE(slide.raw.encoded(), before);
        QCOMPARE(theming::apply(std::nullopt, slide).raw.encoded(), before);
        QCOMPARE(theming::apply(theme, slide).elements()[0].id(), slide.elements()[0].id());
        QVERIFY(!theming::excess(theme));
    }
    void slidesOnTheClipboard()
    {
        ProPresentation p;
        ProCue a = ProCue::blank(ProSize{1920, 1080}), b = ProCue::blank(ProSize{1920, 1080}), c = ProCue::blank(ProSize{1920, 1080});
        const auto words = [](ProCue &cue, const QString &t) { auto s = *cue.slide(); s.setElements({box("A", t), box("B", QString())}); cue.setSlide(s); };
        words(a, "one"); words(b, "two"); words(c, QString());
        p.cues = {a, b, c};
        ProGroup g(QStringLiteral("Verse"), ProColor(1, 0, 0)), h(QStringLiteral("Other"), ProColor(0, 1, 0));
        g.setCueIDs({a.id(), b.id()}); h.setCueIDs({c.id()});
        p.groups = {g, h};
        const auto clip = SlideClip::of(QStringList{a.id().toLower(), c.id(), b.id()}, p);
        QVERIFY(clip);
        QCOMPARE(clip->parts.size(), 2); QCOMPARE(clip->count(), 3);
        QVERIFY(clip->parts[0].isWholeGroup);
        QVERIFY(ProGroup(WireMessage::parse(clip->parts[0].group).value()).cueIDs().isEmpty());
        QVERIFY(!SlideClip::of(QStringList{a.id()}, p)->parts[0].isWholeGroup);
        QVERIFY(!SlideClip::of(QStringList{"none"}, p) && !SlideClip::of(QList<ProCue>{}, "x"));
        QCOMPARE(clip->text(), QStringLiteral("one\n\ntwo"));
        const std::unique_ptr<QMimeData> m(clip->mimeData());
        QVERIFY(SlideClip::isIn(m.get()));
        QCOMPARE(*SlideClip::read(m.get()), *clip);
        QCOMPARE(m->text(), QStringLiteral("one\n\ntwo"));
        // Taking them in gives them identifiers of their own.
        const auto copy = copyOf(a);
        QVERIFY(copy.id() != a.id() && copy.slide()->id() != a.slide()->id() && copy.slide()->elements()[0].id() != a.slide()->elements()[0].id());
        QCOMPARE(copy.raw.encoded().size(), a.raw.encoded().size());
        QCOMPARE(RichText::plain(copy.slide()->elements()[0]), QStringLiteral("one"));
    }
};
AMVON_TEST(ThemeTests)
#include "ThemeTests.moc"
