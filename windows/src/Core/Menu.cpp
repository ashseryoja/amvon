#include "Menu.h"

namespace amvon {

QVariantList OpenMenu::publish(const MenuRows &l)
{
    QVariantList r;
    for (const auto &m : l) {
        if (m.kind == MenuRow::Line) { r.append(QVariantMap{{QStringLiteral("line"), true}}); continue; }
        if (m.kind == MenuRow::Heading) { r.append(QVariantMap{{QStringLiteral("heading"), m.title}}); continue; }
        QVariantMap v{{QStringLiteral("id"), int(rows.size())}, {QStringLiteral("title"), m.title}, {QStringLiteral("symbol"), m.symbol}, {QStringLiteral("dot"), m.dot}, {QStringLiteral("enabled"), m.enabled}, {QStringLiteral("danger"), m.danger}};
        if (m.checkable) v.insert(QStringLiteral("checked"), m.checked);
        rows.append(m);
        rows.last().items.clear();
        if (!m.items.isEmpty()) v.insert(QStringLiteral("items"), publish(m.items));
        r.append(v);
    }
    return r;
}

} // namespace amvon
