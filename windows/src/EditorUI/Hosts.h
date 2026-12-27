#pragma once
#include "Render/SlideRenderer.h"
#include "Core/Feature.h"
#include <QPointer>

namespace amvon::editor {

/// One slide in the list next to the canvas.
struct HostSlide {
    QString id, name;
    ProSlide slide;
    QString section, sectionID;
    std::optional<ProColor> color;
    bool isEnabled = true;
    bool operator==(const HostSlide &) const = default;
};

/// Whatever the canvas is editing: a presentation, a theme, or a single slide such as a prop.
class EditorHost : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    virtual bool canUndo() const = 0;
    virtual bool canRedo() const = 0;
    virtual QString undoName() const = 0;
    virtual void undo() = 0;
    virtual void redo() = 0;
    virtual QList<HostSlide> slides() const = 0;
    virtual std::optional<ProSlide> slide(const QString &id) const = 0;
    virtual void replace(const QString &id, const ProSlide &slide, const QString &action) = 0;
    /// Adds a slide after `id`; a copy of `slide`, or a blank one. Returns its identifier.
    virtual QString insert(const std::optional<ProSlide> &slide, const QString &after, const QString &action) = 0;
    /// Adds the slides of the clipboard after `id`. Returns their identifiers.
    virtual QStringList paste(const SlideClip &clip, const QString &after);
    virtual void remove(const QStringList &ids) = 0;
    /// Writes the file at once, when the app is about to quit.
    virtual void saveNow() {}
    virtual bool canAddSlides() const { return true; }
    /// Slides can be given names and another order here.
    virtual bool canArrange() const { return false; }
    virtual void rename(const QString &id, const QString &name) { Q_UNUSED(id) Q_UNUSED(name) }
    virtual void move(const QString &id, int by) { Q_UNUSED(id) Q_UNUSED(by) }
    /// Slides of a presentation have notes, a transition and actions; others do not.
    virtual PresentationDocument *document() const { return nullptr; }
signals:
    /// After the content changed, by this editor or anything else.
    void changed();
};

class DocumentHost : public EditorHost {
    Q_OBJECT
public:
    explicit DocumentHost(PresentationDocument *d, QObject *parent = nullptr);
    bool canUndo() const override { return doc && doc->canUndo(); }
    bool canRedo() const override { return doc && doc->canRedo(); }
    QString undoName() const override { return doc ? doc->undoName() : QString(); }
    void undo() override { if (doc) doc->undo(); }
    void redo() override { if (doc) doc->redo(); }
    QList<HostSlide> slides() const override;
    std::optional<ProSlide> slide(const QString &id) const override;
    void replace(const QString &id, const ProSlide &slide, const QString &action) override;
    QString insert(const std::optional<ProSlide> &slide, const QString &after, const QString &action) override;
    /// Whole slides: their actions, names and marks come along.
    QStringList paste(const SlideClip &clip, const QString &after) override;
    void remove(const QStringList &ids) override;
    void saveNow() override { if (doc) doc->save(); }
    PresentationDocument *document() const override { return doc; }
private:
    void add(const QList<ProCue> &cues, const QString &after, const QString &action);
    QPointer<PresentationDocument> doc;
};

/// Steps to go back and forward again, for things that are not presentations.
template<class T> class History {
public:
    bool canUndo() const { return !before.isEmpty(); }
    bool canRedo() const { return !after.isEmpty(); }
    QString undoName() const { return before.isEmpty() ? QString() : before.last().first; }
    void add(const QString &name, const T &was) { before.append({name, was}); after.clear(); if (before.size() > 300) before.removeFirst(); }
    /// What to show again. Call only when there is something.
    T undo(const T &now) { auto [name, was] = before.takeLast(); after.append({name, now}); return was; }
    T redo(const T &now) { auto [name, next] = after.takeLast(); before.append({name, now}); return next; }
private:
    QList<std::pair<QString, T>> before, after;
};

/// A slide that lives elsewhere, for example in a prop. Keeps its own undo.
class SingleHost : public EditorHost {
    Q_OBJECT
public:
    SingleHost(const QString &title, const ProSlide &slide, std::function<void(const ProSlide &)> save, QObject *parent = nullptr) : EditorHost(parent), title(title), content(slide), save(std::move(save)) {}
    bool canUndo() const override { return history.canUndo(); }
    bool canRedo() const override { return history.canRedo(); }
    QString undoName() const override { return history.undoName(); }
    void undo() override { if (history.canUndo()) put(history.undo(content)); }
    void redo() override { if (history.canRedo()) put(history.redo(content)); }
    QList<HostSlide> slides() const override { return {{QStringLiteral("single"), title, content, {}, {}, std::nullopt, true}}; }
    std::optional<ProSlide> slide(const QString &) const override { return content; }
    void replace(const QString &id, const ProSlide &slide, const QString &action) override;
    QString insert(const std::optional<ProSlide> &, const QString &, const QString &) override { return {}; }
    QStringList paste(const SlideClip &, const QString &) override { return {}; }
    void remove(const QStringList &) override {}
    bool canAddSlides() const override { return false; }
private:
    void put(const ProSlide &s) { content = s; if (save) save(s); emit changed(); }
    QString title;
    ProSlide content;
    std::function<void(const ProSlide &)> save;
    History<ProSlide> history;
};

/// A copy that can stand beside the original: new identifiers for the object and its builds. `builds`: old → new.
ProElement withNewIdentity(const ProElement &e, QHash<QString, QString> *builds = nullptr);
ProSlide withNewIdentity(const ProSlide &s);
std::optional<ProElement> element(const ProSlide &s, const QString &id);
/// Edits one object in place without rewriting the others.
void editElement(ProSlide &s, const QString &id, const std::function<void(ProElement &)> &change);

} // namespace amvon::editor
