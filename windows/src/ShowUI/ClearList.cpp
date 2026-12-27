#include "ClearList.h"

namespace amvon {

const QList<ClearTarget> &ClearTarget::all()
{
    static const QList<ClearTarget> l{
        {OutputLayer::Slide, QStringLiteral("Slide"), QStringLiteral("textformat"), 2}, {OutputLayer::Media, QStringLiteral("Media"), QStringLiteral("photo"), 3}, {OutputLayer::Props, QStringLiteral("Props"), QStringLiteral("seal"), 4},
        {OutputLayer::Timers, QStringLiteral("Timers"), QStringLiteral("timer"), 5}, {OutputLayer::Announcements, QStringLiteral("Announcements"), QStringLiteral("megaphone"), 6},
        {OutputLayer::Audio, QStringLiteral("Audio"), QStringLiteral("speaker.wave.2"), 7}, {OutputLayer::VideoInput, QStringLiteral("Video input"), QStringLiteral("video"), 0}};
    return l;
}

ClearList::ClearList(QObject *parent) : QAbstractListModel(parent), on(ClearTarget::all().size(), false)
{
    auto *live = AppContext::instance()->live();
    connect(live, &LiveState::settled, this, &ClearList::look);
    look();
}
void ClearList::look()
{
    const auto *live = AppContext::instance()->live();
    const bool before = any();
    for (int i = 0; i < on.size(); ++i) {
        const bool now = live->isActive(ClearTarget::all()[i].layer);
        if (now == on[i]) continue;
        on[i] = now;
        emit dataChanged(index(i), index(i), {OnRole});
    }
    if (any() != before) emit anyChanged();
}
QVariant ClearList::data(const QModelIndex &i, int role) const
{
    if (!i.isValid() || i.row() >= on.size()) return {};
    const auto &t = ClearTarget::all()[i.row()];
    switch (role) {
    case TitleRole: return t.title;
    case SymbolRole: return t.symbol;
    case LetterRole: return t.key ? QStringLiteral("F%1").arg(t.key) : QString();
    case OnRole: return on[i.row()];
    default: return {};
    }
}
void ClearList::clear(int row)
{
    auto *commands = AppContext::instance()->commands();
    if (row < 0) commands->run(Command::clearAll());
    else if (row < on.size()) commands->run(Command::clear(ClearTarget::all()[row].layer));
}

} // namespace amvon
