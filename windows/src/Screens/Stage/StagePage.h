#pragma once
#include "Render/OutputView.h"
#include "Render/RichText.h"
#include "Screens/Setup/Menus.h"
#include "Screens/Setup/Rows.h"

namespace amvon::setup {

class ScreensModel;

/// What a box of a stage layout shows, as people read it: "Words now", "Timer: Sermon".
QString contentTitle(const StageLayoutSpec::Content &c, const Workspace &ws);
bool showsWords(const StageLayoutSpec::Content &c);
/// How big the words of a box are, in the terms of `TextFit`.
TextFit fitOf(const StageLayoutSpec::Box &b);
void putFit(StageLayoutSpec::Box &b, const TextFit &f);

/// The page “Stage layouts”: the list, the chosen layout with its boxes, and the chosen box.
class StagePage : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// {id, name, selected, shownOn}
    Q_PROPERTY(amvon::setup::Rows *layouts READ layouts CONSTANT)
    /// {id, name, x, y, width, height, note}. `note`: drawn on the box while it has nothing to show.
    Q_PROPERTY(amvon::setup::Rows *boxes READ boxes CONSTANT)
    /// Stage screens: {id, name, on}
    Q_PROPERTY(amvon::setup::Rows *screens READ screens CONSTANT)
    /// {id, name, width, height, background, isEmpty}; empty when there is no layout.
    Q_PROPERTY(QVariantMap layout READ layout NOTIFY changed)
    /// The chosen box: {id, title, isTyped, text, showsWords, family, face, faces, fills, size, smallest, largest, color, alignment, x, y, width, height, isFirst, isLast}
    Q_PROPERTY(QVariantMap box READ box NOTIFY changed)
    /// The layout for its picture.
    Q_PROPERTY(QVariant shown READ shown NOTIFY changed)
    /// Set while the page can be seen: only then it follows what is on air.
    Q_PROPERTY(bool active MEMBER isActive NOTIFY activeChanged)
    Q_PROPERTY(QStringList families READ families CONSTANT)
public:
    explicit StagePage(ScreensModel *model);
    Rows *layouts() { return &layoutRows; }
    Rows *boxes() { return &boxRows; }
    Rows *screens() { return &screenRows; }
    QVariantMap layout() const { return layoutMap; }
    QVariantMap box() const { return boxMap; }
    QVariant shown() const { return picture; }
    static QStringList families();

    std::optional<StageLayoutSpec> selected() const;
    Q_INVOKABLE void choose(const QString &id);
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void addBuiltIn();
    /// Changes the layout: name, width, height, background.
    Q_INVOKABLE void put(const QString &field, const QVariant &value);
    Q_INVOKABLE void assign(const QString &screen);
    // Boxes
    Q_INVOKABLE void chooseBox(const QString &id);
    Q_INVOKABLE void moveBox(const QString &id, const QRectF &frame);
    Q_INVOKABLE void removeBox(const QString &id);
    Q_INVOKABLE void duplicateBox();
    Q_INVOKABLE void shiftBox(int by);
    /// One change of `TextFitFields`: {fills}, {size}, {smallest} or {largest}.
    Q_INVOKABLE void setFit(const QVariantMap &change);
    /// Changes the chosen box, by a name in `box`.
    Q_INVOKABLE void putBox(const QString &field, const QVariant &value);
signals:
    void changed();
    void activeChanged();
    void askDelete(const QString &id, const QString &name);
private:
    void refresh();
    void addMenus();
    void add(StageLayoutSpec l);
    void duplicate(const QUuid &id);
    void insert(const StageLayoutSpec::Content &c);
    void editLayout(const std::function<void(StageLayoutSpec &)> &change);
    void editBox(const QUuid &id, const std::function<void(StageLayoutSpec::Box &)> &change);
    QList<MenuEntry> contentMenu(const std::optional<StageLayoutSpec::Content> &now, const std::function<void(const StageLayoutSpec::Content &)> &pick) const;
    ScreensModel *model;
    Rows layoutRows, boxRows, screenRows;
    QVariantMap layoutMap, boxMap;
    QVariant picture;
    QUuid chosenBox;
    bool isActive = false;
};

/// A stage screen with a layout of its own: `StagePreview { layout: Setup.stage.shown }`.
class StagePreview : public OutputView {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariant layout READ layout WRITE setLayoutValue NOTIFY layoutChanged)
public:
    using OutputView::OutputView;
    QVariant layout() const { return value; }
    void setLayoutValue(const QVariant &v)
    {
        if (v.isValid() == value.isValid() && (!v.isValid() || v.value<StageLayoutSpec>() == value.value<StageLayoutSpec>())) return;
        value = v;
        setLayout(v.isValid() ? std::optional(v.value<StageLayoutSpec>()) : std::nullopt);
        emit layoutChanged();
    }
signals:
    void layoutChanged();
private:
    QVariant value;
};

} // namespace amvon::setup
