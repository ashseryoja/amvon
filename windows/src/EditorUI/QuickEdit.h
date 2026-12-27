#pragma once
#include "Surface.h"
#include <QQuickWindow>

namespace amvon::editor {

/// One slide with nothing around it. A click on words starts typing in them; nothing can be moved or restyled here.
class QuickSurface : public SlideSurface {
    Q_OBJECT
    QML_NAMED_ELEMENT(SlideWords)
public:
    explicit QuickSurface(QQuickItem *parent = nullptr) : SlideSurface(parent) {}
    /// The box a click means. Words under the pointer come first, then the box around them: boxes may lie over each other.
    std::optional<ProElement> hit(const QPointF &v) const;
    /// Starts typing in a box, with the caret after the last letter.
    void begin(const QString &id);
    /// The next box, from top to bottom and around.
    void step(int d);
    /// Ctrl+W closes the panel first, then the window.
    bool take(const KeyShortcut &s) override;
signals:
    /// Esc.
    void escaped();
protected:
    void paintOver(QPainter *p) override;
    void layoutSlide() override;
    void leaveTyping() override { emit escaped(); }
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override { event->accept(); isSelecting = false; }
    void mouseDoubleClickEvent(QMouseEvent *event) override { if (isSamePress(ulong(event->timestamp()))) event->accept(); else mousePressEvent(event); }
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *) override { hover({}); }
    void keyPressEvent(QKeyEvent *event) override;
private:
    bool takes(int key, Qt::KeyboardModifiers m);
    void hover(const QString &id);
    QString hovered;
};

/// The small panel over the slides in which the words of one slide are fixed. It stays on its slide while the show goes on around it.
class QuickEdit : public QObject {
    Q_OBJECT
public:
    explicit QuickEdit(AppContext *context, QObject *parent = nullptr);
    ~QuickEdit() override;
    static constexpr double edge = 8, head = 38;
    struct Place { QRectF frame; QSizeF slide; };
    /// Where the panel goes: its slide lies over `place`, larger, and the whole of it stays inside `room`.
    static Place layout(const QRectF &place, const ProSize &slide, const QRectF &room);
    void open(const QString &cue, PresentationDocument *doc, const QRectF &place, const QRectF &room, QQuickWindow *window);
    bool isOpen() const { return panel; }
    /// The popup itself, for tests.
    QObject *popup() const { return panel; }
    QuickSurface *surface() const { return view; }
public slots:
    /// What was typed is kept.
    void close();
private:
    AppContext *context;
    QPointer<QObject> panel;
    QPointer<QuickSurface> view;
    QPointer<QQuickItem> before;
    QPointer<PresentationDocument> document;
    QString cue;
    QObject *bag = nullptr;
};

/// Windows with the full editor for slides kept elsewhere: props, masks, the look of verses and timers.
class SlideWindows : public QObject {
    Q_OBJECT
public:
    explicit SlideWindows(AppContext *context, QObject *parent = nullptr) : QObject(parent), context(context) {}
    void open(const QString &title, const ProSlide &slide, std::function<void(const ProSlide &)> save);
private:
    struct Entry { QPointer<QQuickWindow> window; QPointer<SlideEditor> editor; QString title; };
    AppContext *context;
    QList<Entry> all;
};

} // namespace amvon::editor
