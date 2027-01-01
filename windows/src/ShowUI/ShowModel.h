#pragma once
#include "Arrangements.h"
#include "OnAir.h"
#include "OptionsModel.h"
#include "Questions.h"
#include "SlideChanges.h"
#include "SlideDrag.h"
#include "SlideList.h"
#include "SlideLooks.h"
#include "SlideMedia.h"
#include "SlideOrder.h"
#include "SlideSelection.h"
#include <QPointer>
#include <QQuickWindow>

namespace amvon {

class AutoAdvance;
class LibraryModel;

/// The main view: the presentation that is open, and showing its slides with the mouse and the keyboard. In QML: `Show`.
/// The slides, what is chosen and on air, the ways to change them, the sidebar and the options are parts of their own; this one brings them together when the presentation or its content changes.
class ShowModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Show)
    QML_SINGLETON
    Q_PROPERTY(amvon::OptionsModel *options MEMBER options CONSTANT)
    Q_PROPERTY(amvon::Questions *questions MEMBER questions CONSTANT)
    Q_PROPERTY(amvon::SlideLooks *looks MEMBER looks CONSTANT)
    Q_PROPERTY(amvon::SlideList *slides MEMBER slides CONSTANT)
    Q_PROPERTY(amvon::SlideSelection *selection MEMBER selection CONSTANT)
    Q_PROPERTY(amvon::OnAir *air MEMBER air CONSTANT)
    Q_PROPERTY(amvon::SlideOrder *order MEMBER order CONSTANT)
    Q_PROPERTY(amvon::SlideChanges *changes MEMBER changes CONSTANT)
    Q_PROPERTY(amvon::SlideDrag *drag MEMBER drag CONSTANT)
    Q_PROPERTY(amvon::LibraryModel *library MEMBER library CONSTANT)
    Q_PROPERTY(amvon::Arrangements *arrangements MEMBER arrangements CONSTANT)
    Q_PROPERTY(amvon::AutoAdvance *clock MEMBER clock CONSTANT)
    Q_PROPERTY(bool isOpen READ isOpen NOTIFY documentChanged)
    Q_PROPERTY(QString title READ title NOTIFY documentChanged)
    /// What is wrong with the file.
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)
    /// The number being typed.
    Q_PROPERTY(QString typed READ typed NOTIFY typedChanged)
public:
    explicit ShowModel(AppContext *c, QObject *parent = nullptr);
    ~ShowModel() override;
    static ShowModel *create(QQmlEngine *, QJSEngine *);
    static ShowModel *instance();

    AppContext *const context;
    OptionsModel *const options;
    Questions *const questions;
    SlideLooks *const looks;
    SlideList *const slides;
    SlideSelection *const selection;
    OnAir *const air;
    SlideOrder *const order;
    SlideChanges *const changes;
    SlideMedia *const media;
    SlideDrag *const drag;
    LibraryModel *const library;
    Arrangements *const arrangements;
    AutoAdvance *const clock;

    // The presentation
    PresentationDocument *document() const { return slides->document(); }
    bool isOpen() const { return document(); }
    QString title() const { return document() ? document()->name() : QString(); }
    QString problem() const { return document() ? document()->error() : QString(); }
    Q_INVOKABLE void reloadFromDisk();
    /// Writes what is open now to a new file next to the old one, and returns to the version on disk for the old one.
    Q_INVOKABLE void saveCopy();
    /// Reads the slides again, and lets everything that goes by them follow.
    void rebuild();
    /// Everything that can be opened from here is there: a new workspace offers to bring songs over.
    Q_INVOKABLE bool offersImport() const;
    Q_INVOKABLE void importLibrary();

    // Showing
    /// The slide goes to the layer its presentation belongs to; `asAnnouncement` decides otherwise for this once.
    bool show(const SlideEntry &e, std::optional<bool> asAnnouncement = {});
    void showSelected(std::optional<bool> asAnnouncement = {});
    /// Space and arrows. They follow the operator: a newly opened presentation starts, instead of the old one going on.
    void step(int d);
    /// A letter or digit key: slides with that key first, then groups, each time the next one after the current place.
    bool press(const QString &key);
    /// The number of a slide is typed, and Return shows it.
    void type(const QString &digit) { setTyped(digits.size() < 4 ? digits + digit : digit); }
    void untype() { setTyped(digits.chopped(1)); }
    void commitNumber();
    const QString &typed() const { return digits; }
    void setTyped(const QString &t);
    /// A click chooses, and shows if that is wanted. `row` −1: on the ground between the slides, where nothing is chosen.
    Q_INVOKABLE void clickRow(int row, int modifiers, int count);
    /// Chooses the slide and shows it.
    Q_INVOKABLE void showRow(int row);
    /// The slide on air, or else the first chosen one. −1: none.
    Q_INVOKABLE int currentRow() const;

    /// Opens the small window over a slide in which its words are fixed: the given slide, the first selected one or the one on air. Nothing is shown on a screen by this.
    void quickEdit(const QString &id = {});
    bool canQuickEdit(const SlideEntry &e) const;
    /// The slide stands still at `place` in the window.
    Q_INVOKABLE void openQuickEdit(int row, const QRectF &place, const QRectF &room);

    // The keyboard
    /// Where the operator clicked last: Delete is meant for what is chosen there.
    enum class Side { Slides, Sidebar };
    Side side = Side::Slides;
    QPointer<QQuickWindow> window;
    Q_INVOKABLE void setWindow(QQuickWindow *w) { window = w; emit windowChanged(); }
    /// Gives the keyboard back to the slides, for example after a search.
    void takeKeys() { emit wantsKeys(); }
    /// False while text is being typed or another mode is in front.
    bool hasFocus() const;
    /// The letter or digit of a key as slides use it, empty for others.
    Q_INVOKABLE QString keyName(int key, quint32 scanCode, int modifiers) const;
signals:
    void windowChanged();
    void documentChanged();
    void problemChanged();
    void typedChanged();
    /// Scroll so that this row can be seen. `start`: a presentation was opened, so nothing has to glide.
    void reveal(int row, bool start);
    void wantsKeys();
    void quickWanted(int row);
private:
    void open(PresentationDocument *d);
    void liveStep(int d);
    void showChosen(const SlideEntry &e) { const auto one = e; selection->select(one.id); show(one); }
    void revealRow(int row) { if (row >= 0 && !isCalm) emit reveal(row, false); }

    QList<QMetaObject::Connection> links;
    QString digits;
    /// A click is being carried out: the slide is under the pointer, so the page stays where it is.
    bool isCalm = false;
};

} // namespace amvon
