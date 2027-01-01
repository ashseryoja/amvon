#include "Questions.h"

namespace amvon {

void Questions::present(const Sheet &s) { if (context->ui()->mode() != u"show") context->ui()->setMode(QStringLiteral("show")); question = s; emit changed(); }
QVariantMap Questions::sheetMap() const
{
    static const char *names[] = {"", "name", "confirm", "advance", "hotKey", "new", "pick"};
    if (question.kind == Sheet::Kind::None) return {};
    const auto *list = question.playlist.isNull() ? nullptr : context->workspace()->playlists.find(question.playlist);
    return {{QStringLiteral("kind"), QString::fromLatin1(names[int(question.kind)])}, {QStringLiteral("title"), list ? QStringLiteral("Add to “%1”").arg(list->name) : question.title}, {QStringLiteral("text"), question.text},
            {QStringLiteral("button"), question.button}, {QStringLiteral("hint"), question.hint}, {QStringLiteral("isAlert"), question.isAlert}, {QStringLiteral("key"), question.key ? ProKey::name(*question.key).value_or(QString()) : QString()}};
}
void Questions::answer(const QVariant &value)
{
    const Sheet s = question;
    if (s.kind == Sheet::Kind::Name && value.toString().trimmed().isEmpty()) return;
    dismiss();
    if (s.kind == Sheet::Kind::Name && s.name) s.name(value.toString().trimmed());
    else if (s.kind == Sheet::Kind::Confirm && s.confirm) s.confirm();
    else if (s.kind == Sheet::Kind::HotKey && s.chosen) s.chosen(ProKey::code(value.toString()));
}
void Questions::dismiss() { if (question.kind == Sheet::Kind::None) return; question = {}; emit changed(); }

} // namespace amvon
