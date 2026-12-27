#pragma once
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
    /// The boxes of the look for the canvas: [{part, title, x, y, width, height, rotation}], and the size of the slide.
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
    /// Fonts that can draw the letters of the text, and the others.
    Q_PROPERTY(QStringList fittingFonts READ fittingFonts NOTIFY fontsChanged)
    Q_PROPERTY(QStringList otherFonts READ otherFonts NOTIFY fontsChanged)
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
    void change(const ProSlide &s);
    void edit(Part p, const std::function<void(ProElement &)> &f);
    std::optional<ProElement> element(Part p) const;
    QVariantMap style() const;
    Q_INVOKABLE void set(const QString &name, const QVariant &value);
    /// What changed of `fit`; null takes a limit away.
    Q_INVOKABLE void setFit(const QVariantMap &change);
    /// From the canvas: where a drag of (dx, dy) leaves a box that began at `from`, in whole points of the slide. Edges and the centre pull a little.
    Q_INVOKABLE void drag(int part, const QVariantMap &from, qreal dx, qreal dy, bool resizes);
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
    QStringList otherFonts() const { return others; }

    BibleModel *const bible;
    std::optional<ProSlide> slide_;
    bool own = false;
    int part_ = 0, trial_ = 0;
    QTimer pause;
    mutable std::optional<std::optional<Shown>> kept;
    QStringList fitting, others;
};

} // namespace amvon
