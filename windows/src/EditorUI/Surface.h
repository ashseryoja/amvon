#pragma once
#include "SlideEditor.h"
#include "Render/LiveValues.h"
#include <QElapsedTimer>
#include <QQuickItem>
#include <QVariant>

namespace amvon::editor {

/// A slide ready to be drawn on another thread as the audience gets it, but without the words of the object being typed in.
struct SlideDrawing {
    ProSlide slide;
    QString without;
    QHash<QUrl, QString> files;
    /// `full`: the whole slide in points; `region`: the part of it that is wanted; `density`: pixels per point.
    QImage draw(const QSizeF &full, const QRectF &region, double density) const;
};
SlideDrawing drawing(const ProSlide &s, const QString &without, AppContext *context);
/// Stands in the editor for a picture or video whose file is gone. It is never shown to the audience.
QImage missingPicture(const QString &name);

/// The slide being edited and the words being typed on it. The canvas and the quick edit window build on it.
/// Keys, letters composed by an input method, clicks and the clipboard go to the words while something is typed.
class SlideSurface : public QQuickItem {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(amvon::editor::SlideEditor *editor READ editor WRITE setEditor NOTIFY editorChanged)
    /// The design's colours: `design: DS`.
    Q_PROPERTY(QObject *design MEMBER design NOTIFY designChanged)
    /// Rounds the corners of a slide that is seen whole.
    Q_PROPERTY(double radius MEMBER round)
    // As text fields have them. The first is nothing while nothing is typed, so the shell knows whether keys are letters.
    Q_PROPERTY(QVariant cursorPosition READ cursorPosition NOTIFY typed)
    Q_PROPERTY(bool readOnly READ readOnly CONSTANT)
    Q_PROPERTY(QString selectedText READ selectedText NOTIFY typed)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY typed)
public:
    explicit SlideSurface(QQuickItem *parent = nullptr);
    ~SlideSurface() override;
    SlideEditor *editor() const { return e; }
    void setEditor(SlideEditor *v);
    /// Whether shortcuts of the editor work here.
    virtual bool takesCommands() const { return false; }
    /// A shortcut of the program that means something of its own here. True when it was used up.
    virtual bool take(const KeyShortcut &) { return false; }

    // Place
    double scale() const { return k; }
    QPointF origin() const { return corner; }
    QSizeF slideSize() const;
    QRectF slideRect() const { return {corner, slideSize() * k}; }
    QPointF toSlide(const QPointF &p) const { return (p - corner) / k; }
    QPointF toView(const QPointF &p) const { return corner + p * k; }
    QTransform placement() const { return QTransform(k, 0, 0, k, corner.x(), corner.y()); }

    /// A colour of the design, by its name.
    QColor color(const char *name) const;

    // The words
    QVariant cursorPosition() const;
    bool readOnly() const { return false; }
    QString selectedText() const;
    bool canPaste() const;
    Q_INVOKABLE void cut();
    Q_INVOKABLE void copy();
    Q_INVOKABLE void paste();
    Q_INVOKABLE void selectAll();
    /// Where a point of the view is in the text.
    int positionAt(const QPointF &v) const;
    /// Files of pictures may have changed, gone or come back: the slide is drawn once more. What is there stays until then.
    void lookAgain() { isStale = true; refresh(); }
    /// Draws right away instead of on another thread. For tests and pictures.
    bool isDirect = false;
    /// What is on the screen now, without the scene graph.
    QImage snapshot(double density);
signals:
    void editorChanged();
    void designChanged();
    void typed();
    /// Right click: `items` for ListMenu.qml, empty while typing, when the menu of text fields opens.
    void menuWanted(const QPointF &at, const QVariantList &items);
protected:
    /// Everything over the slide.
    virtual void paintOver(QPainter *p) = 0;
    /// Works `k` and `corner` out again.
    virtual void layoutSlide() = 0;
    virtual void refreshed() {}
    /// Something is being dragged, so drawing may be coarser.
    virtual bool isBusy() const { return false; }
    /// Esc while typing.
    virtual void leaveTyping();
    void refresh();
    /// Only what lies over the slide changed.
    void touch();

    bool typingKey(QKeyEvent *event);
    /// A press on the words. False when it is not in the object being typed in.
    bool typingPress(const QPointF &v, int clicks, Qt::KeyboardModifiers m);
    void typingDrag(const QPointF &v);
    void paintWords(QPainter *p) const;
    /// The object being typed in on the slide, turned but not mirrored.
    QTransform typingPlace() const;

    void componentComplete() override;
    void geometryChange(const QRectF &now, const QRectF &before) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;
    void updatePolish() override;
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery q) const override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void mouseUngrabEvent() override;

    QPointer<SlideEditor> e;
    double k = 0.5;
    QPointF corner;
    /// Clicks in quick succession, counted here because Qt knows only two.
    int countClicks(const QPointF &v, ulong time);
    /// The second press of two comes once as a press and then again as a double click.
    bool isSamePress(ulong time) const { return clicks > 0 && time == lastTime; }
    bool isSelecting = false;
private:
    struct Key { ProSlide slide; QString without; QRectF region; QSizeF full; double density = 0; bool operator==(const Key &) const = default; };
    void requestPicture(bool now);
    void took(const Key &key, const QImage &image, double seconds);
    double density() const;
    void blink();
    void startCaret();
    QObject *design = nullptr;
    double round = 0;
    Key shown, asked;
    QImage picture, over;
    bool isDrawing = false, isStale = false, newPicture = false, newOver = false, dirtyOver = true, caretOn = true;
    /// Typing began or ended: the words change their layer, and both have to change in one frame.
    bool switches = false;
    double slowest = 0;
    QTimer caret;
    QPointF lastClick;
    ulong lastTime = 0;
    int clicks = 0;
    std::pair<int, int> grabbed{0, 0};
    int grabKind = 1;
};

/// White over a dark edge, so it reads on any slide.
void outline(QPainter *p, const QPainterPath &path, const QColor &ink, bool dashed = false, double width = 1);
/// Shows through where the slide has no background.
void checker(QPainter *p, const QRectF &r, const QColor &ground, const QColor &cell);

} // namespace amvon::editor
