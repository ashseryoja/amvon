#pragma once
#include "Core/Undo.h"
#include "Interchange/Bible/Scripture.h"
#include "Interchange/Bible/ScriptureLook.h"
#include <QObject>
#include <QSizeF>
#include <QTimer>
#include <QVariant>
#include <qqmlregistration.h>

namespace amvon {

class BibleModel;

/// The look verses wear on the screens. A change is on the screens at once, and in the settings a moment later. In QML: `Bible.look`.
class BibleLook : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// A look of their own. Otherwise verses follow the style of each screen.
    Q_PROPERTY(bool own READ isOwn WRITE use NOTIFY changed)
    /// The box being changed: 0 the verse, 1 the reference.
    Q_PROPERTY(int part READ part WRITE setPart NOTIFY changed)
    /// The verse the look is tried on: 0 the chosen one, 1 the shortest, 2 the longest of the open chapter.
    Q_PROPERTY(int trial READ trial WRITE setTrial NOTIFY changed)
    Q_PROPERTY(bool hasReference READ hasReference WRITE setHasReference NOTIFY changed)
    Q_PROPERTY(bool addsTranslation READ addsTranslation WRITE setAddsTranslation NOTIFY changed)
    /// The boxes of the look for the canvas: [{id, name, x, y, width, height, rotation}] with the number of the part as `id`, and the size of the slide.
    Q_PROPERTY(QVariantList boxes READ boxes NOTIFY changed)
    Q_PROPERTY(QSizeF canvas READ canvas NOTIFY changed)
    /// A verse as people will see it, what it is called and how many slides it takes.
    Q_PROPERTY(QVariant sample READ sample NOTIFY changed)
    Q_PROPERTY(QString sampleTitle READ sampleTitle NOTIFY changed)
    Q_PROPERTY(int sampleParts READ sampleParts NOTIFY changed)
    /// The style of the chosen box under names of its own: family, alignment, bold, italic, color, lines, capitals, shadow, bar, barColor, vertical, x, y, width, height. Change them with `set`.
    Q_PROPERTY(QVariantMap style READ style NOTIFY changed)
    /// The size of its letters: {fills, size, smallest, largest, isEven}, how big they are on the sample, and whether all of it fits. Change it with `setFit`.
    Q_PROPERTY(QVariantMap fit READ fit NOTIFY changed)
    /// A verse is on the screen now.
    Q_PROPERTY(bool live READ isLive NOTIFY changed)
    /// The full editor for slides is there.
    Q_PROPERTY(bool canEdit READ canEdit NOTIFY changed)
    /// The window has an undo of its own, so that nothing behind it changes.
    Q_PROPERTY(amvon::UndoHub *undo READ undo CONSTANT)
    /// Fonts that can draw the letters of the text.
    Q_PROPERTY(QStringList fittingFonts READ fittingFonts NOTIFY fontsChanged)
    struct State { std::optional<ProSlide> slide; bool own = false; bool operator==(const State &) const = default; };
public:
    using Part = scripturelook::Part;
    explicit BibleLook(BibleModel *b);
    ~BibleLook() override;
    const std::optional<ProSlide> &slide() const { return slide_; }
    bool isOwn() const { return own; }
    /// What verses wear now. Nothing: the style of the screen.
    std::optional<ProSlide> used() const { return own ? slide_ : std::nullopt; }
    void use(bool own);
    int part() const { return part_; }
    void setPart(int p);
    int trial() const { return trial_; }
    Q_INVOKABLE void setTrial(int t);
    bool hasReference() const;
    void setHasReference(bool v);
    bool addsTranslation() const;
    void setAddsTranslation(bool v);
    /// `key`: for what is dragged or typed, so that it is one step to take back.
    void change(const ProSlide &s, const QString &name = QStringLiteral("Look"), const QString &key = {}) { change(State{s, own}, name, key); }
    void edit(Part p, const std::function<void(ProElement &)> &f, const QString &name = QStringLiteral("Style"), const QString &key = {});
    UndoHub *undo() { return &hub; }
    std::optional<ProElement> element(Part p) const;
    QVariantMap style() const;
    Q_INVOKABLE void set(const QString &name, const QVariant &value);
    /// What changed of `fit`; null takes a limit away.
    Q_INVOKABLE void setFit(const QVariantMap &change);
    /// From the canvas.
    Q_INVOKABLE void place(int part, const QRectF &frame);
    /// Both boxes: 0 the whole picture, 1 its upper part, 2 its lower part.
    Q_INVOKABLE void arrange(int place);
    Q_INVOKABLE void startOver();
    Q_INVOKABLE void openEditor();
    /// Looks which fonts have the letters of the open text.
    Q_INVOKABLE void sortFonts();
    void store();
    /// Writes what waits.
    void flush() { if (pause.isActive()) store(); }
signals:
    void changed();
    void fontsChanged();
private:
    void change(const State &s, const QString &name, const QString &key);
    void put(const State &s);
    /// An option of the slides that is changed in this window, and taken back there.
    template<class T> void option(const QString &name, T ScriptureOptions::*k, const T &v);
    ProSize size() const;
    ProSlide standard() const;
    void publish();
    QVariantList boxes() const;
    QSizeF canvas() const;
    struct Shown { ProSlide slide; QString title; int parts = 1; };
    const std::optional<Shown> &shown() const;
    QVariant sample() const { return shown() ? QVariant::fromValue(shown()->slide) : QVariant(); }
    QString sampleTitle() const { return shown() ? shown()->title : QString(); }
    int sampleParts() const { return shown() ? shown()->parts : 1; }
    QVariantMap fit() const;
    bool isLive() const;
    bool canEdit() const;
    QStringList fittingFonts() const { return fitting; }

    BibleModel *const bible;
    UndoHub hub;
    std::optional<ProSlide> slide_;
    bool own = false;
    int part_ = 0, trial_ = 0;
    QTimer pause;
    mutable std::optional<std::optional<Shown>> kept;
    QStringList fitting;
};

} // namespace amvon
