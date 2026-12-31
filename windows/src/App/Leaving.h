#pragma once
#include "Core/Feature.h"
#include <QPointer>

class QQuickWindow;

namespace amvon {

/// Quitting. It asks only when something would be lost or people would notice, and never keeps the computer from shutting down.
class Leaving : public QObject {
    Q_OBJECT
public:
    Leaving(AppContext *context, QQuickWindow *main);
    struct Question { QString title, detail, action; };
    /// Saves everything first. Nothing when quitting does no harm.
    std::optional<Question> question();
    /// What the menu and the icon beside the clock call.
    void leave();
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
private slots:
    void answered(bool quits);
private:
    void ask(const Question &q);
    AppContext *context;
    QQuickWindow *main;
    QPointer<PresentationDocument> lost;
    bool agreed = false;
};

} // namespace amvon
