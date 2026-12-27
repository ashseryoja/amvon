#pragma once
#include "Core/Feature.h"

namespace amvon {

/// Runs the commands of the menus from anywhere in the app, by the position of the keys: they also work while a Russian or Armenian keyboard is active.
class Shortcuts : public QObject {
    Q_OBJECT
public:
    explicit Shortcuts(AppContext *c, QObject *parent = nullptr) : QObject(parent), context(c) {}
    /// True while words are being typed in this window.
    static bool isTyping(QObject *window);
signals:
    /// Alt by itself or F10, as in every Windows program.
    void menuWanted();
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    AppContext *context;
    bool resending = false, onlyAlt = false;
};

} // namespace amvon
