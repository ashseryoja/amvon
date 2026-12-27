#pragma once
#include "RunningOrder.h"
#include <QUuid>

namespace amvon {

/// Small questions, asked on a sheet over the main window.
struct Sheet {
    enum class Kind { None, Name, Confirm, Advance, HotKey, NewPresentation, Pick };
    Kind kind = Kind::None;
    QString title, text, button, hint;
    /// Only something to read, with one button.
    bool isAlert = false;
    /// It takes something away.
    bool isDanger = false;
    Cues slides;                              ///< advance: empty for all
    std::optional<int> key;                   ///< hot key: the present one
    QUuid playlist, before;                   ///< pick
    std::function<void(const QString &)> name;
    std::function<void()> confirm;
    std::function<void(std::optional<int>)> chosen;

    static Sheet ask(const QString &title, const QString &text, const QString &button, std::function<void(const QString &)> f, const QString &hint = {}) { Sheet s; s.kind = Kind::Name; s.title = title; s.text = text; s.button = button; s.hint = hint; s.name = std::move(f); return s; }
    static Sheet sure(const QString &title, const QString &text, const QString &button, std::function<void()> f) { Sheet s; s.kind = Kind::Confirm; s.title = title; s.text = text; s.button = button; s.isDanger = true; s.confirm = std::move(f); return s; }
    static Sheet alert(const QString &title, const QString &text) { Sheet s; s.kind = Kind::Confirm; s.title = title; s.text = text; s.button = QStringLiteral("OK"); s.isAlert = true; return s; }
    static Sheet advance(const Cues &slides) { Sheet s; s.kind = Kind::Advance; s.slides = slides; return s; }
    static Sheet hotKey(const QString &title, std::optional<int> key, std::function<void(std::optional<int>)> f) { Sheet s; s.kind = Kind::HotKey; s.title = title; s.key = key; s.chosen = std::move(f); return s; }
    static Sheet newPresentation() { Sheet s; s.kind = Kind::NewPresentation; return s; }
    static Sheet pick(const QUuid &list, const QUuid &before = {}) { Sheet s; s.kind = Kind::Pick; s.playlist = list; s.before = before; return s; }
};
/// Files to choose in the dialog of the system.
struct FileWish {
    QString title, button;
    QStringList filters;
    bool isFolder = false, several = false;
    std::function<void(const QStringList &)> then;
};

} // namespace amvon
