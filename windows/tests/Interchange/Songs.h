#pragma once
#include "Core/Documents.h"
#include "Core/Feature.h"
#include "Core/SlideActions.h"
#include "Support.h"

namespace amvon::tests {

/// A presentation with two groups, a disabled slide, a background, a macro and a field no program knows.
inline ProPresentation song(const QString &name = QStringLiteral("Sample"), const QString &media = {}, const QString &macro = {})
{
    const DeckBuilder b;
    auto slide = [&](const QList<DeckBuilder::Named> &t) { return b.cue(b.boxes(t)); };
    const QString first = QStringLiteral("Original");
    auto p = b.presentation(name, {{QStringLiteral("Verse 1"), {slide({{first, QStringLiteral("one\ntwo")}, {QStringLiteral("Armenian"), QStringLiteral("մեկ")}}), slide({{first, QStringLiteral("three")}})}}, {QStringLiteral("Chorus"), {slide({{first, QStringLiteral("four")}}), slide({{first, QStringLiteral("hidden")}})}}});
    p.cues[3].setEnabled(false);
    if (!media.isEmpty()) {
        ProAction a(ProAction::Media);
        a.setMedia(ProMedia(QUrl::fromLocalFile(media), ProMedia::Content::Image, {64, 36}));
        p.cues[0].setActions(p.cues[0].actions() + QList{a});
    }
    if (!macro.isEmpty()) {
        ProAction a(ProAction::Macro);
        a.raw.edit({40}, [&](WireMessage &m) { m.setMessage(1, ProReference{macro, QStringLiteral("Lights")}.raw()); });
        p.cues[1].setActions(p.cues[1].actions() + QList{a});
    }
    p.raw.setString(777, QStringLiteral("keep me"));
    return p;
}
/// A program of its own with an empty workspace.
struct Place {
    Workspace ws;
    AppContext c{&ws};
    explicit Place(const QString &root) : ws(root) {}
    QString songs(const QString &name = {}) const { return ws.librariesPath() + QStringLiteral("/Songs") + (name.isEmpty() ? QString() : u'/' + name); }
};
inline ProPresentation opened(const QString &path) { const auto p = ProPresentation::parse(content(path)); if (!p) qFatal("no presentation"); return *p; }

} // namespace amvon::tests
