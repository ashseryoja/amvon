#pragma once
#include <QStringList>
#include <functional>

/// What every module asks of the system around the program: its sound, File Explorer and the dialogs that open files.
namespace amvon::desktop {

/// The sound for “that is not possible now”. Silent with AMVON_SILENT and in tests.
void beep();
/// How many there were: for tests.
int beeps();
/// Opens the folder of these files in File Explorer and selects them; a folder by itself is opened.
void reveal(const QStringList &paths);
/// "Show in File Explorer", with the word of the system.
QString revealTitle();

struct Choice {
    QString title, button;
    /// Endings without the point; empty for every file.
    QStringList endings;
    /// What the list of files calls them.
    QString kinds = QStringLiteral("Files");
    bool folder = false, many = false;
    /// The folder the dialog opens in.
    QString start;
};
/// `then` gets the paths, unless the user thought better of it. A dialog does not stop what is on air.
void choose(const Choice &c, std::function<void(const QStringList &)> then);
void save(const QString &title, const QString &name, const QString &ending, std::function<void(const QString &)> then);
/// Tests answer in place of the user.
extern std::function<QStringList(const Choice &)> answer;

namespace system { void beep(); void reveal(const QStringList &paths); }
} // namespace amvon::desktop
