#pragma once
#include "Core/Menu.h"
#include "MaskArt.h"
#include "Screens/Setup/Rows.h"
#include <qqmlregistration.h>

namespace amvon::setup {

class ScreensModel;

/// The page “Masks”: the list, the chosen mask with its parts, and the chosen part.
class MasksPage : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// {id, name, selected, used}
    Q_PROPERTY(amvon::setup::Rows *masks READ masks CONSTANT)
    /// Parts of the chosen mask from back to front, for the canvas: {id, name, x, y, width, height, rotation, note}
    Q_PROPERTY(amvon::setup::Rows *boxes READ boxes CONSTANT)
    /// The same from front to back, for the list: {id, name}
    Q_PROPERTY(amvon::setup::Rows *parts READ parts CONSTANT)
    /// Audience screens: {id, name, on}
    Q_PROPERTY(amvon::setup::Rows *screens READ screens CONSTANT)
    /// {id, name, width, height, isEmpty}; empty when there is no mask.
    Q_PROPERTY(QVariantMap mask READ mask NOTIFY changed)
    /// The chosen part: {id, kind, shape, color, opacity, softEdge, turn, x, y, width, height, isFirst, isLast, isMissing}. `kind`: Cover, Opening, Picture.
    Q_PROPERTY(QVariantMap part READ part NOTIFY changed)
    /// The mask as a slide, for its picture.
    Q_PROPERTY(QVariant slide READ slide NOTIFY changed)
    Q_PROPERTY(QString lookName READ lookName NOTIFY changed)
    /// [{value, title, symbol}]
    Q_PROPERTY(QVariantList shapes READ shapes CONSTANT)
    /// Whether the slide editor is there to open a mask in it.
    Q_PROPERTY(bool canEditSlide READ canEditSlide NOTIFY changed)
public:
    explicit MasksPage(ScreensModel *model);
    Rows *masks() { return &maskRows; }
    Rows *boxes() { return &boxRows; }
    Rows *parts() { return &partRows; }
    Rows *screens() { return &screenRows; }
    QVariantMap mask() const { return maskMap; }
    QVariantMap part() const { return partMap; }
    QVariant slide() const { return picture; }
    QString lookName() const;
    QVariantList shapes() const;
    bool canEditSlide() const;

    std::optional<MaskSpec> selected() const;
    Q_INVOKABLE void choose(const QString &id);
    Q_INVOKABLE void rename(const QString &name);
    Q_INVOKABLE void duplicate(const QString &id);
    /// The first ready-made mask, for the empty page.
    Q_INVOKABLE void addRound();
    Q_INVOKABLE void addEmpty();
    /// Puts the chosen mask on a screen of the Look on air, or takes it off.
    Q_INVOKABLE void use(const QString &screen, bool on);
    // Parts
    Q_INVOKABLE void choosePart(const QString &id);
    Q_INVOKABLE void movePart(const QString &id, const QRectF &frame);
    Q_INVOKABLE void removePart(const QString &id);
    /// Changes one value of the chosen part, by its name in `part`.
    Q_INVOKABLE void put(const QString &field, const QVariant &value);
    Q_INVOKABLE void coverAll();
    Q_INVOKABLE void shift(int by);
    Q_INVOKABLE void addPicture(const QUrl &file);
    Q_INVOKABLE void openInEditor();
signals:
    void changed();
    void askPicture();
    void failed(const QString &title, const QString &text);
private:
    void refresh();
    void addMenus();
    void add(const QString &name, const QList<ProElement> &parts);
    void insert(const ProElement &e);
    /// `what`: see `EditedList::change`.
    void editSlide(const std::function<void(ProSlide &)> &change, const QString &what = {});
    void editPart(const QString &id, const std::function<void(ProElement &)> &change, const QString &what = {});
    ProSize canvas() const;
    MenuRows maskMenu(const QUuid &id) const;
    ScreensModel *model;
    Rows maskRows, boxRows, partRows, screenRows;
    QVariantMap maskMap, partMap;
    QVariant picture;
    QString chosenPart;
};

} // namespace amvon::setup
