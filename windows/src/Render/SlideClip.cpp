#include "SlideRenderer.h"
#include "Core/Workspace.h"
#include <QJsonDocument>
#include <QMimeData>
#include <QSet>

namespace amvon {

QList<ProCue> SlideClip::cues() const { QList<ProCue> o; for (const auto &p : parts) for (const auto &c : p.cues) if (const auto m = WireMessage::parse(c)) o.append(ProCue(*m)); return o; }
std::optional<SlideClip> SlideClip::of(const QStringList &ids, const ProPresentation &p)
{
    QSet<QString> wanted;
    for (const auto &id : ids) wanted.insert(id.toUpper());
    SlideClip clip;
    for (const auto &g : p.groups) {
        const auto all = g.cueIDs();
        auto bare = g;
        bare.setCueIDs({});
        Part part{bare.raw.encoded(), {}, false};
        for (const auto &id : all) if (wanted.contains(id.toUpper())) if (const auto *c = p.cue(id)) {
            auto one = *c;
            // Verses keep their look wherever they go.
            if (p.isScripture()) one.setScripture(true);
            part.cues.append(one.raw.encoded());
        }
        part.isWholeGroup = part.cues.size() == all.size();
        if (!part.cues.isEmpty()) clip.parts.append(part);
    }
    return clip.parts.isEmpty() ? std::nullopt : std::optional(clip);
}
std::optional<SlideClip> SlideClip::of(const QList<ProCue> &cues, const QString &name)
{
    if (cues.isEmpty()) return std::nullopt;
    Part part{ProGroup(name, ProColor(0.35, 0.38, 0.43)).raw.encoded(), {}, false};
    for (const auto &c : cues) part.cues.append(c.raw.encoded());
    return SlideClip{{part}};
}
bool SlideClip::isIn(const QMimeData *m) { return m && m->hasFormat(QLatin1String(DragKind::slides)); }
std::optional<SlideClip> SlideClip::read(const QMimeData *m)
{
    SlideClip c;
    return isIn(m) && json::read(QJsonDocument::fromJson(m->data(QLatin1String(DragKind::slides))).object(), c) ? std::optional(c) : std::nullopt;
}
QMimeData *SlideClip::mimeData(const std::optional<QString> &words) const
{
    auto *m = new QMimeData;
    m->setData(QLatin1String(DragKind::slides), QJsonDocument(json::write(*this).toObject()).toJson(QJsonDocument::Compact));
    m->setText(words.value_or(text()));
    return m;
}
QString SlideClip::text() const
{
    QStringList o;
    for (const auto &c : cues()) if (const auto s = c.slide()) {
        QStringList w;
        for (const auto &e : s->elements()) if (const auto t = RichText::plain(e); !t.isEmpty()) w.append(t);
        if (!w.isEmpty()) o.append(w.join(u'\n'));
    }
    return o.join(QStringLiteral("\n\n"));
}
ProCue copyOf(const ProCue &c)
{
    QSet<QString> ids{c.id()};
    for (const auto &a : c.actions()) { ids.insert(a.id()); if (const auto m = a.media()) ids.insert(m->id()); }
    if (const auto s = c.slide()) {
        ids.insert(s->id());
        for (const auto &e : s->elements()) { ids.insert(e.id()); for (const int n : {2, 3}) if (const auto m = e.raw.at({n, 1})) if (const auto id = m->string(1)) ids.insert(*id); }
    }
    auto data = c.raw.encoded();
    // Every identifier is 36 characters long, so replacing the text keeps all lengths in the message right.
    for (const auto &old : std::as_const(ids)) if (const auto from = old.toUtf8(); from.size() == 36) data.replace(from, newProID().toUtf8());
    const auto m = WireMessage::parse(data);
    return m ? ProCue(*m) : c;
}

} // namespace amvon
