#include "Desk.h"
#include <QSignalSpy>

using namespace amvon;
using namespace amvon::tests;

/// What outputs say to the operator.
class QuestionTests : public QObject {
    Q_OBJECT
    static void keep(const QImage &i, const char *name) { if (const QString f = qEnvironmentVariable("AMVON_KEEP"); !f.isEmpty()) i.save(f + u'/' + QLatin1String(name)); }
    /// The question over a page, as it appears in the window of the operator.
    struct Asked {
        Desk desk;
        std::unique_ptr<QObject> question;
        QString answer;
        Asked()
        {
            QQmlComponent c(&desk.engine, QUrl(QStringLiteral("qrc:/qt/qml/Amvon/Screens/CoverQuestion.qml")));
            question.reset(c.createWithInitialProperties({{"display", "Built-in display"}, {"parent", QVariant::fromValue(desk.window.contentItem())}}));
            for (const auto &e : c.errors()) desk.warnings.append(e.toString());
            auto *ear = new CoverAnswerEar(question.get()); ear->done = [this](const QString &a) { answer = a; };
            connect(question.get(), SIGNAL(answered(QString)), ear, SLOT(hear(QString)));
            QTest::qWait(250);
        }
    };
private slots:
    void everyAnswer_data() { QTest::addColumn<QString>("button"); QTest::addColumn<QString>("answer"); QTest::newRow("free") << "Keep it free" << "free"; QTest::newRow("window") << "Use a window" << "window"; QTest::newRow("cover") << "Cover it" << "cover"; }
    void everyAnswer()
    {
        QFETCH(QString, button); QFETCH(QString, answer);
        Asked a; keep(a.desk.draw(), "question.png"); QCOMPARE(a.desk.warnings, QStringList()); QVERIFY(a.answer.isEmpty());
        QVERIFY(a.desk.click(button)); QTRY_COMPARE(a.answer, answer);
    }
    void escapeKeepsTheDisplayFree() { Asked a; QTest::keyClick(&a.desk.window, Qt::Key_Escape); QTRY_COMPARE(a.answer, QStringLiteral("free")); }
    void returnKeepsTheDisplayFree() { Asked a; QTest::keyClick(&a.desk.window, Qt::Key_Return); QTRY_COMPARE(a.answer, QStringLiteral("free")); }
    void theCardOfADisplay()
    {
        Desk desk; QQmlComponent c(&desk.engine, QUrl(QStringLiteral("qrc:/qt/qml/Amvon/Screens/IdentifyCard.qml")));
        std::unique_ptr<QObject> card(c.createWithInitialProperties({{"number", 2}, {"name", "Projector"}, {"detail", projector().summary()}, {"parent", QVariant::fromValue(desk.window.contentItem())}}));
        QVERIFY2(card, qPrintable(c.errorString())); keep(desk.draw(), "card.png"); QCOMPARE(desk.warnings, QStringList());
    }
};
AMVON_TEST(QuestionTests)
#include "QuestionTests.moc"
