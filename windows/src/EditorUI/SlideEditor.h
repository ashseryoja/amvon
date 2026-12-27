#pragma once
#include "Geometry.h"
#include "Hosts.h"
#include "Typing.h"
#include <QMimeData>

namespace amvon::editor {

/// State and operations of one open canvas. Every change goes to the host as one undo step per gesture.
class SlideEditor : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString slideID READ slideID NOTIFY slideChanged)
    Q_PROPERTY(int selected READ selectedCount NOTIFY selectionChanged)
    Q_PROPERTY(QString tool READ toolName WRITE setToolName NOTIFY toolChanged)
    Q_PROPERTY(bool isTyping READ isTyping NOTIFY typingChanged)
    Q_PROPERTY(double zoom READ zoom NOTIFY zoomed)
    Q_PROPERTY(bool canAddSlides READ canAddSlides CONSTANT)
public:
    enum class Tool { Select, Pen, Freehand, Points };
    /// Takes `host` over.
    SlideEditor(AppContext *context, EditorHost *host, const QString &slide = {}, QObject *parent = nullptr);
    ~SlideEditor() override;
    AppContext *const context;
    EditorHost *const host;

    const QString &slideID() const { return shownID; }
    bool hasSlide() const { return !shownID.isEmpty(); }
    /// What the canvas shows: the host's slide plus the gesture in progress.
    const ProSlide &slide() const { return now; }
    const QList<HostSlide> &slides() const { return list; }
    const QList<ProElement> &elements() const { return objects; }
    const ProElement *element(const QString &id) const;
    /// In no particular order.
    const QSet<QString> &selection() const { return picked; }
    void select(const QSet<QString> &ids);
    QList<ProElement> selected() const;
    int selectedCount() const { return int(picked.size()); }
    Tool tool() const { return t; }
    /// The object whose points are being edited.
    const QString &pointsOf() const { return outlined; }
    void setTool(Tool v, const QString &object = {});
    QString toolName() const;
    void setToolName(const QString &n);
    TypingSession *typing() const { return session; }
    bool isTyping() const { return session; }
    bool canAddSlides() const { return host->canAddSlides(); }

    // Slides
    Q_INVOKABLE void show(const QString &id);
    void reload();
    Q_INVOKABLE void addSlide(bool copying = false);
    Q_INVOKABLE void deleteSlide();
    Q_INVOKABLE void step(int d);

    // Changes
    /// Changes the slide. While the mouse button is down (dragging a slider or a colour) steps are gathered into one.
    void apply(const QString &name, const std::function<void(ProSlide &)> &change);
    /// Shows a gesture in progress; `commit` or `cancel` must follow.
    void preview(const QString &name, const ProSlide &s);
    Q_INVOKABLE void commit();
    void cancel();
    void flush() { if (!pending.isEmpty()) commit(); }
    /// Changes each selected object that is not locked.
    void applySelected(const QString &name, const std::function<void(ProElement &)> &change, bool includingLocked = false);
    /// Words being typed go back first, then the presentation or theme.
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    bool canUndo() const;
    bool canRedo() const;
    /// Ends what is being typed or dragged and writes the file: the program is about to end.
    void finish();

    // Text
    /// Changes the style of the letters selected while typing, otherwise of whole boxes.
    void style(const QString &name, const Styling &change, bool paragraphs = false);
    /// Changes how big the words of the selected boxes get. Ends typing, because the sizes of what is typed may change.
    void fit(const std::function<void(TextFit &)> &change);
    /// Styles to show in the inspector, one per run in use.
    QList<TextStyle> styles() const;
    void toggleBold();
    void toggleItalic();
    void toggleUnderline();
    void toggleStrike();
    void resizeText(double k);
    void beginTyping(const QString &id, bool selectAll = false);
    void endTyping();

    // Objects
    void insert(const QList<ProElement> &list, const QString &name, bool select = true);
    ProRect center(double w, double h) const;
    void insertText();
    void insertShape(const ProShape &s, const QString &name);
    void insertLine();
    /// Adds a drawn outline given in slide coordinates.
    void insertPath(const QList<ProPathPoint> &points, bool closed);
    /// The slide links to the files where they are; see `Workspace::home`. `passing`: they are about to disappear and are copied.
    void insertFiles(const QStringList &paths, const std::optional<QPointF> &at = std::nullopt, bool passing = false);
    static std::optional<ProElement> objectFor(const QString &path, AppContext *context, const ProSlide &slide, const QString &name, const std::optional<QPointF> &at, bool passing);
    QString freeName(const QString &base) const;
    void remove();
    void duplicate(double shift = 20);
    void selectAll();
    void selectNext(int d);

    enum class Order { Front, Forward, Backward, Back };
    void arrange(Order o);
    /// Moves an object in the list, front first as shown there. An empty `target`: to the end.
    void move(const QString &id, const QString &target);
    enum class Side { Left, CenterX, Right, Top, CenterY, Bottom };
    /// One object aligns to the slide, several to each other.
    void align(Side s, std::optional<bool> toSlide = std::nullopt);
    /// Equal gaps between three or more objects.
    void distribute(bool horizontally);
    void fillSlide();

    // Clipboard
    static constexpr auto clip = "application/x-amvon-objects";
    /// Where Copy and Paste go. Tests have one of their own.
    struct Board { std::function<const QMimeData *()> read; std::function<void(QMimeData *)> write; };
    Board board;
    bool copy();
    void cut();
    void paste(const QMimeData *from = nullptr, const std::optional<QPointF> &at = std::nullopt);
    bool canPaste() const;
    /// Slides copied in the list of slides, in Show or on the Bible page come in behind this one.
    void pasteSlides(const QMimeData *from = nullptr);
    void copySlide(const QString &id);
    /// Style to put on, copied from an object.
    static std::optional<ProElement> copiedStyle;
    void copyStyle();
    void pasteStyle();

    // View
    double zoom() const { return scale; }
    /// The canvas says how large it shows the slide.
    void setZoom(double k) { if (k == scale) return; scale = k; emit zoomed(); }
    /// 0 fits the slide into the view.
    Q_INVOKABLE void requestZoom(double k) { emit zoomRequested(k); }
    Q_INVOKABLE void zoomBy(double k) { emit zoomRequested(scale * k); }
signals:
    /// The slide shown, its content or another one.
    void slideChanged();
    void slidesChanged();
    void selectionChanged();
    void toolChanged();
    void typingChanged();
    /// Letters, caret or looks of what is being typed.
    void typed();
    void copiedStyleChanged();
    void zoomed();
    void zoomRequested(double k);
    /// "Add image or video…": the view asks for the files.
    void picturesWanted();
private:
    void setSlide(const ProSlide &s);
    /// The selected objects whose words a style is about: text boxes, or shapes when only shapes are selected.
    QList<ProElement> written() const;
    QString shownID, outlined, pending;
    ProSlide now;
    QList<ProElement> objects;
    QList<HostSlide> list;
    QSet<QString> picked;
    Tool t = Tool::Select;
    TypingSession *session = nullptr;
    QTimer poll;
    double scale = 0.5;
};

/// The kind of a file by its ending: a picture, a video, or nothing the canvas can take.
std::optional<ProMedia::Content> pictureKind(const QString &path);
QStringList pictureEndings();
QStringList videoEndings();

} // namespace amvon::editor
