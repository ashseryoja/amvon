#pragma once
#include "SlideEditor.h"

namespace amvon::editor {

class SlideSurface;

/// Everything that can be done to objects, once: for the menu bar, the context menu and the keyboard.
struct EditorCommand {
    QString title;
    KeyShortcut key;
    std::function<void(SlideEditor *)> run;
    /// Nothing: whenever something is selected.
    std::function<bool(const SlideEditor *)> isEnabled = {};
    bool enabled(const SlideEditor *e) const { return isEnabled ? isEnabled(e) : e->selectedCount() > 0; }
};
namespace commands {
const QList<EditorCommand> &insert();
const QList<EditorCommand> &arrange();
const QList<EditorCommand> &style();
const QList<EditorCommand> &text();
const QList<EditorCommand> &view();
/// All of them, as they stand in the menu.
const QList<EditorCommand> &all();
const EditorCommand *find(const QString &title);
/// False when it is not a command or cannot run now.
bool run(const QString &title, SlideEditor *e);
bool run(const KeyShortcut &key, SlideEditor *e);
/// [{title, key, enabled, checked, line, items}] for CommandMenu.qml. `under`: the objects under the pointer, front first.
QVariantList contextMenu(const SlideEditor *e, const QList<ProElement> &under);
QVariantMap entry(const EditorCommand &c, const SlideEditor *e);
/// Carries out what was chosen in a context menu, by its `id`.
void choose(const QString &id, SlideEditor *e);
}

/// Which editor the menu bar works on: the one in the window in front.
class EditorFocus : public QObject {
    Q_OBJECT
public:
    explicit EditorFocus(AppContext *context, QObject *parent = nullptr);
    ~EditorFocus() override;
    static EditorFocus *shared() { return one; }
    void placed(SlideSurface *s);
    void gone(SlideSurface *s);
    void update();
    SlideEditor *editor() const { return front; }
private:
    static EditorFocus *one;
    AppContext *context;
    QList<SlideSurface *> all;
    QPointer<SlideEditor> front;
    bool hasEditor = false;
};

} // namespace amvon::editor
