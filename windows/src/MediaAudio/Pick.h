#pragma once
#include "Core/Models.h"
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <functional>
#include <qqmlregistration.h>

/// The dialogs of the system and File Explorer, as this module needs them. They do not stop what is on air.
namespace amvon::pick {
struct Choice {
    QString title, button;
    /// "*.mp4 *.mov"; empty for a folder.
    QString patterns, kinds;
    bool folder = false, many = false;
    QString start;
};
void open(const Choice &c, std::function<void(const QStringList &)> then);
/// Opens the folder of a file and selects it there.
void reveal(const QString &path);
/// "Show in File Explorer", with the word of the system.
QString revealTitle();
/// Tests answer in place of the user.
extern std::function<QStringList(const Choice &)> answer;
namespace system { void reveal(const QString &path); }

/// What a dialog in QML asks and tells.
class Request : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString title MEMBER title CONSTANT)
    Q_PROPERTY(QString button MEMBER button CONSTANT)
    Q_PROPERTY(QStringList filters MEMBER filters CONSTANT)
    Q_PROPERTY(bool many MEMBER many CONSTANT)
    Q_PROPERTY(QUrl start MEMBER start CONSTANT)
public:
    using QObject::QObject;
    QString title, button;
    QStringList filters;
    bool many = false;
    QUrl start;
    std::function<void(const QList<QUrl> &)> done;
    Q_INVOKABLE void take(const QList<QUrl> &urls) { if (done) done(urls); }
};
}
