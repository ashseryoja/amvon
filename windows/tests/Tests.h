#pragma once
#include <QObject>
#include <QTemporaryDir>
#include <QtTest>
#include <functional>

// One program per module. In tests/<Module>/<Name>Tests.cpp:
//
//     #include "Tests.h"
//     class TimerTests : public QObject {
//         Q_OBJECT
//     private slots:
//         void countsDown() { QCOMPARE(…, …); }
//     };
//     AMVON_TEST(TimerTests)
//     #include "TimerTests.moc"
//
// Run all: ShowUITests · one class: ShowUITests TimerTests · one test: ShowUITests TimerTests countsDown
// Tests never touch the user's data, make sound, open windows on the screen or use the network beyond this computer.

namespace amvon::tests {
struct Entry { const char *name; std::function<QObject *()> make; };
QList<Entry> &all();
struct Registrar { Registrar(const char *name, std::function<QObject *()> make) { all().append({name, std::move(make)}); } };
/// A file of this module's test folder.
inline QString data(const QString &name) { return QStringLiteral(AMVON_TEST_DATA "/") + name; }
/// Presentations made by the Mac app, by ProPresenter and by hand: samples/ of the repository.
inline QString sample(const QString &name) { return QStringLiteral(AMVON_SAMPLES "/") + name; }
}
#define AMVON_TEST(Class) static const amvon::tests::Registrar registrar##Class(#Class, [] { return new Class; });
