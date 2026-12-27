#pragma once
#include "SlideEditor.h"
#include "Core/RowList.h"
#include <qqmlregistration.h>

// What stands behind the lists and pages around the canvas.

namespace amvon::editor {

/// The editor for the open presentation, starting on the slide chosen in show mode.
class EditorKeeper : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(amvon::editor::SlideEditor *editor READ editor NOTIFY editorChanged)
public:
    explicit EditorKeeper(QObject *parent = nullptr);
    ~EditorKeeper() override;
    SlideEditor *editor() const { return e; }
    /// Writes down what is being typed. Show mode opens on the slide that was being edited.
    void leave();
signals:
    void editorChanged();
private:
    void follow();
    AppContext *context;
    SlideEditor *e = nullptr;
};

/// The slides at the left of the canvas.
class SlideList : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(amvon::editor::SlideEditor *editor READ editor WRITE setEditor NOTIFY editorChanged)
    /// {number, name, section, color, slide, ratio, isOn, isTight, isShown}; `section` only where one begins.
    Q_PROPERTY(amvon::RowList *rows READ rows CONSTANT)
    Q_PROPERTY(int current READ current NOTIFY currentChanged)
    Q_PROPERTY(bool canAdd READ canAdd NOTIFY editorChanged)
    Q_PROPERTY(bool canArrange READ canArrange NOTIFY editorChanged)
    Q_PROPERTY(bool canCopy READ canCopy NOTIFY editorChanged)
public:
    explicit SlideList(QObject *parent = nullptr);
    SlideEditor *editor() const { return e; }
    void setEditor(SlideEditor *v);
    RowList *rows() const { return list; }
    int current() const { return e ? list->indexOf(e->slideID()) : -1; }
    bool canAdd() const { return e && e->canAddSlides(); }
    bool canArrange() const { return e && e->host->canArrange(); }
    bool canCopy() const { return e && e->host->document(); }
    /// Slides were copied here, in Show or on the Bible page.
    Q_INVOKABLE bool canPaste() const;
    Q_INVOKABLE void add(const QString &after, bool copying = false);
    Q_INVOKABLE void copy(const QString &id);
    Q_INVOKABLE void paste(const QString &after);
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void rename(const QString &id, const QString &name) { if (e) { e->flush(); e->host->rename(id, name); } }
    Q_INVOKABLE void move(const QString &id, int by) { if (e) { e->endTyping(); e->flush(); e->host->move(id, by); } }
signals:
    void editorChanged();
    void currentChanged();
private:
    void refresh();
    QPointer<SlideEditor> e;
    RowList *list;
    /// Whether words fit is worked out only for slides that changed.
    struct Tight { ProSlide slide; bool isTight = false; };
    QHash<QString, Tight> known;
    int shown = -1;
};

/// The objects of a slide, front first.
class ObjectList : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(amvon::editor::SlideEditor *editor READ editor WRITE setEditor NOTIFY editorChanged)
    /// {title, symbol, isHidden, isLocked, isOutside, isSelected}
    Q_PROPERTY(amvon::RowList *rows READ rows CONSTANT)
public:
    explicit ObjectList(QObject *parent = nullptr);
    SlideEditor *editor() const { return e; }
    void setEditor(SlideEditor *v);
    RowList *rows() const { return list; }
    /// With Shift or Ctrl it is added to those chosen, or taken away again.
    Q_INVOKABLE void click(const QString &id);
    Q_INVOKABLE void toggleLock(const QString &id);
    Q_INVOKABLE void toggleHidden(const QString &id);
    /// Puts an object before another one in the list; an empty `before` to the end.
    Q_INVOKABLE void move(const QString &id, const QString &before);
    /// Chooses the object if it is not yet, and gives the menu for CommandMenu.qml.
    Q_INVOKABLE QVariantList menu(const QString &id);
    Q_INVOKABLE void choose(const QString &command);
signals:
    void editorChanged();
private:
    void refresh();
    QPointer<SlideEditor> e;
    RowList *list;
};

/// The tools over the canvas.
class CanvasTools : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(amvon::editor::SlideEditor *editor READ editor WRITE setEditor NOTIFY editorChanged)
    Q_PROPERTY(bool hasGuides READ hasGuides NOTIFY changed)
    /// The guides can be put on the other slides of the presentation.
    Q_PROPERTY(bool hasOthers READ hasOthers NOTIFY changed)
    /// "Pictures and videos (*.png …)" for the dialog.
    Q_PROPERTY(QStringList filters READ filters CONSTANT)
public:
    explicit CanvasTools(QObject *parent = nullptr) : QObject(parent) {}
    SlideEditor *editor() const { return e; }
    void setEditor(SlideEditor *v);
    bool hasGuides() const { return e && !guides(e->slide()).isEmpty(); }
    bool hasOthers() const;
    static QStringList filters();
    Q_INVOKABLE void addText() { if (e) e->insertText(); }
    /// By its title in the menu of shapes, or "Line".
    Q_INVOKABLE void addShape(const QString &title);
    /// [{id, title, symbol}]
    Q_INVOKABLE QVariantList shapes() const;
    Q_INVOKABLE void addFiles(const QList<QUrl> &files);
    Q_INVOKABLE void addGuides();
    Q_INVOKABLE void removeGuides();
    Q_INVOKABLE void useGuidesEverywhere();
signals:
    void editorChanged();
    void changed();
private:
    QPointer<SlideEditor> e;
};

} // namespace amvon::editor
