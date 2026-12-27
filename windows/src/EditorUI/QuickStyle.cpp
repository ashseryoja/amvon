#include "QuickStyle.h"
#include "LetterRows.h"
#include "Themes.h"
#include <QGuiApplication>
#include <algorithm>

namespace amvon::editor {

QuickStyle::QuickStyle(PresentationDocument *d, const QSet<QString> &selected, QObject *parent) : PropertySheet(parent), doc(d)
{
    if (doc) {
        for (const auto &c : doc->content().cues) if (selected.contains(c.id())) chosen.insert(c.id());
        connect(doc, &PresentationDocument::contentChanged, this, [this] { if (pending.isEmpty()) reload(); });
    }
    all = chosen.isEmpty();
    poll.setInterval(50);
    connect(&poll, &QTimer::timeout, this, [this] { if (!QGuiApplication::mouseButtons()) commit(); });
    StyleTarget t;
    t.styles = [this] {
        QList<TextStyle> out;
        if (const auto e = sample()) {
            const auto r = RichText::styled(*e);
            for (const auto &run : r.runs) out.append(run.style);
            if (out.isEmpty()) out.append(RichText::baseStyle(*e));
        }
        return out;
    };
    t.boxes = [this] { const auto e = sample(); return e ? QList<ProElement>{*e} : QList<ProElement>(); };
    t.style = [this](const QString &name, const Styling &f, bool) { change(name, [f](ProElement &e) { restyle(e, f); settle(e); }); };
    t.change = [this](const QString &name, const Change &f) { change(name, f); };
    t.fit = [this](const std::function<void(TextFit &)> &f) { change(QStringLiteral("Text size"), [f](ProElement &e) { TextFit::edit(e, f); settle(e); }); };
    const QString page = QStringLiteral("text");
    addLetterRows([this, page](const QString &key, std::function<QVariant()> get, std::function<void(const QVariant &)> set) { add(page, key, std::move(get), std::move(set)); }, t);
    setPages({page});
    reload();
}
QList<ProSlide> QuickStyle::slides() const
{
    QList<ProSlide> out;
    if (doc) for (const auto &c : doc->content().cues) if (all || chosen.contains(c.id())) if (const auto s = c.slide()) out.append(*s);
    return out;
}
std::optional<ProElement> QuickStyle::sample() const
{
    if (shown) for (const auto &e : shown->elements()) if (matches(e)) return e;
    return std::nullopt;
}
QStringList QuickStyle::names() const
{
    QStringList out;
    for (const auto &s : slides()) for (const auto &e : s.elements()) if (isTextBox(e) && !e.name().isEmpty() && !out.contains(e.name())) out.append(e.name());
    return out;
}
void QuickStyle::setWhole(bool v) { if (v == all) return; commit(); all = v; reload(); }
void QuickStyle::setBox(const QString &v) { if (v == only) return; commit(); only = v; reload(); }
void QuickStyle::reload()
{
    const auto list = slides();
    shown.reset();
    tooTight = 0;
    for (const auto &s : list) {
        const auto l = s.elements();
        if (!shown && std::any_of(l.cbegin(), l.cend(), [this](const ProElement &e) { return matches(e); })) shown = s;
        if (std::any_of(l.cbegin(), l.cend(), [](const ProElement &e) { return !e.isHidden() && TextLayout::overflows(e); })) ++tooTight;
    }
    if (!shown && !list.isEmpty()) shown = list.first();
    refresh();
    emit changed();
}
void QuickStyle::put(ProSlide &s, const Change &f) const
{
    const auto was = s.elements();
    auto l = was;
    for (auto &e : l) if (matches(e) && !e.isLocked()) f(e);
    if (l != was) s.setElements(l);
}
void QuickStyle::change(const QString &name, const Change &f)
{
    if (shown) put(*shown, f);
    if (!pending.isEmpty() && pending.last().first == name) pending.removeLast();
    pending.append({name, f});
    if (!QGuiApplication::mouseButtons()) { commit(); return; }
    if (!poll.isActive()) poll.start();
    refresh();
    emit changed();
}
void QuickStyle::commit()
{
    poll.stop();
    if (pending.isEmpty() || !doc) return;
    const auto list = std::exchange(pending, {});
    doc->edit(list.last().first, [&](ProPresentation &p) {
        for (auto &c : p.cues) if (all || chosen.contains(c.id())) if (const auto was = c.slide()) {
            auto s = *was;
            for (const auto &[name, f] : list) put(s, f);
            if (!(s == *was)) c.setSlide(s);
        }
    });
    reload();
}
void QuickStyle::applyTheme(const QVariant &theme)
{
    if (!theme.canConvert<ProSlide>()) return;
    commit();
    themes::apply(theme.value<ProSlide>(), doc, all ? std::nullopt : std::optional(chosen));
    reload();
}

OpenPresentation::OpenPresentation(QObject *parent) : QObject(parent)
{
    auto *d = AppContext::instance()->documents();
    connect(d, &DocumentStore::currentChanged, this, [this, d] {
        if (doc) doc->disconnect(this);
        doc = d->current();
        if (doc) connect(doc, &PresentationDocument::contentChanged, this, &OpenPresentation::look);
        emit replaced();
        look();
    });
    doc = d->current();
    if (doc) connect(doc, &PresentationDocument::contentChanged, this, &OpenPresentation::look);
    look();
}
void OpenPresentation::look() { const bool now = doc && !doc->content().cues.isEmpty(); if (now != has) { has = now; emit changed(); } }

} // namespace amvon::editor
