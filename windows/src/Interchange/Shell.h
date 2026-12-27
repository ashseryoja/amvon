#pragma once
#include <QImage>
#include <QStringList>
#include <functional>

/// What this module asks of the system and of its dialogs.
namespace amvon::shell {
/// The sound for “that is not possible now”. Silent with AMVON_SILENT.
void beep();
/// Opens the folder of a file in File Explorer and selects it.
void reveal(const QString &path);

struct Choice {
    QString title, button;
    /// Endings without the point; empty for every file.
    QStringList extensions;
    /// What the list of files calls them.
    QString kinds = QStringLiteral("Files");
    bool folder = false, many = false;
    /// The folder the dialog opens in.
    QString start;
};
/// The dialogs of the system. `then` gets the paths, or nothing if the user thought better of it. They do not stop what is on air.
void choose(const Choice &c, std::function<void(const QStringList &)> then);
void save(const QString &title, const QString &name, const QString &extension, std::function<void(const QString &)> then);
/// Tests answer in place of the user.
extern std::function<QStringList(const Choice &)> answer;

/// A small picture of a file: of a photo or a frame of a film. Null if there is none. For any thread.
QImage picture(const QString &path, const QSize &size);

namespace system { void beep(); void reveal(const QString &path); QImage picture(const QString &path, const QSize &size); }
} // namespace amvon::shell
