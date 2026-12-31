#include "Notices.h"
#include <QTimer>

namespace amvon {

int Notices::post(const QString &text, bool isError, const QString &button, std::function<void()> action)
{
    const int id = ++last;
    shown = Notice{id, text, isError, button, std::move(action)};
    emit changed();
    QTimer::singleShot(isError ? 12000 : 6000, this, [this, id] { dismiss(id); });
    return id;
}
QVariantMap Notices::current() const { return shown ? QVariantMap{{"id", shown->id}, {"text", shown->text}, {"isError", shown->isError}, {"button", shown->button}} : QVariantMap(); }
void Notices::act()
{
    if (!shown) return;
    const auto run = shown->action;
    dismiss();
    if (run) run();
}
void Notices::dismiss() { if (!shown) return; shown.reset(); emit changed(); }

} // namespace amvon
