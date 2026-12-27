#include "Desk.h"

using namespace amvon;

class PageTests : public QObject {
    Q_OBJECT
private slots:
    void openWithoutComplaints_data() { QTest::addColumn<QString>("file"); for (const char *f : {"NetworkSettings", "MidiSettings", "OscSettings", "TimecodeWindow", "CalendarWindow", "TimelineWindow"}) QTest::newRow(f) << QString::fromLatin1(f); }
    void openWithoutComplaints()
    {
        QFETCH(QString, file); Desk d; d.open(qPrintable(file)); QCOMPARE(d.warnings, QStringList());
    }
};
AMVON_TEST(PageTests)
#include "PageTests.moc"
