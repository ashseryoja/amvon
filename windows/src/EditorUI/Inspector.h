#pragma once
#include "PropertySheet.h"
#include "Core/RowList.h"

namespace amvon::editor {

/// What the inspectors show about the slide and the selected objects. In QML: `Inspector { editor: … }`.
class Inspector : public PropertySheet {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(amvon::editor::SlideEditor *editor READ editor WRITE setEditor NOTIFY editorChanged)
    /// "text", "shape", "build" or "slide": the one that fits what is selected, unless the chosen one still does.
    Q_PROPERTY(QString tab READ tab WRITE setTab NOTIFY tabChanged)
    /// {key, number, title, isIn, start, isSelected}
    Q_PROPERTY(amvon::RowList *steps READ steps CONSTANT)
public:
    explicit Inspector(QObject *parent = nullptr);
    SlideEditor *editor() const { return e; }
    void setEditor(SlideEditor *v);
    const QString &tab() const { return page; }
    void setTab(const QString &v);
    /// The operator's own choice: the next object opens on it as well.
    Q_INVOKABLE void choose(const QString &tab);
    RowList *steps() const { return order; }
    /// Moves a build before another one; an empty `before` puts it at the end.
    Q_INVOKABLE void moveStep(const QString &id, const QString &before);
    Q_INVOKABLE void selectStep(int row);
    /// Lists that are looked up when their menu opens, for ListMenu.qml: "shapes", "linkSources", "timers", "objects", "bin", "conditions".
    Q_INVOKABLE QVariantList menu(const QString &name) const;
    Q_INVOKABLE void align(const QString &side);
    Q_INVOKABLE void distribute(bool horizontally) { if (e) { e->distribute(horizontally); e->commit(); } }
    Q_INVOKABLE void arrange(const QString &order);
    Q_INVOKABLE void fillSlide() { if (e) { e->fillSlide(); e->commit(); } }
    Q_INVOKABLE void copyStyle() { if (e) e->copyStyle(); }
    Q_INVOKABLE void pasteStyle() { if (e) { e->pasteStyle(); e->commit(); } }
    Q_INVOKABLE void resizeText(double k) { if (e) { e->resizeText(k); e->commit(); } }
    /// Fills the selected objects with a picture or video.
    Q_INVOKABLE void putMedia(const QString &path);
    Q_INVOKABLE void putFile(const QUrl &file);
    Q_INVOKABLE void applyTheme(const QVariant &theme, bool everywhere);
    /// Words of the notes; styles they came with stay.
    Q_INVOKABLE void writeNotes(const QString &words, const QString &slide);
signals:
    void editorChanged();
    void tabChanged();
protected:
    void undo() override { if (e) e->undo(); }
    void redo() override { if (e) e->redo(); }
private:
    void settle();
    void update();
    void addShape();
    void addText();
    void addSlide();
    void addBuilds();
    void resizeSlides(const ProSize &z);
    QPointer<SlideEditor> e;
    QString page = QStringLiteral("slide");
    RowList *order;
    bool scales = true;
};

/// Every ready-made shape, for adding one and for changing one.
struct ShapeChoice { ProShape shape; QString title, symbol; };
const QList<ShapeChoice> &readyShapes();
QString shapeTitle(const ProShape &s);


/// Builds of one slide, in the order they run.
namespace builds {
struct Step { QString id; ProElement element; bool isIn = true; ProBuild build; };
QList<Step> steps(const ProSlide &s);
/// Adds or removes builds of the selected objects and keeps the slide's order list in step.
void set(SlideEditor *e, bool isIn, bool on);
void move(SlideEditor *e, const QString &id, const QString &before);
}

} // namespace amvon::editor
