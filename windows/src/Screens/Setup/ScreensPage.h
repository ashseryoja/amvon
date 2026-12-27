#pragma once
#include "Rows.h"
#include "Screens/Outputs/Destination.h"
#include <QPointer>

namespace amvon::setup {

class ScreensModel;

/// The page “Screens”: all screens, the chosen one, and the settings of its chosen output.
/// QML reads `screen` and `target` as objects and writes single values with `put`.
class ScreensPage : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// Entries: {id, name, detail, onAir, problem, receivers, selected}
    Q_PROPERTY(amvon::setup::Rows *audience READ audience CONSTANT)
    Q_PROPERTY(amvon::setup::Rows *stage READ stage CONSTANT)
    /// Outputs of the chosen screen: {index, name, label, selected}
    Q_PROPERTY(amvon::setup::Rows *outputs READ outputs CONSTANT)
    /// The chosen screen: {id, name, size, isStage, background, arrangement, arrangementTitle, rows, columns, count, overlap, layout, pattern, aspect}. Empty when there is none.
    Q_PROPERTY(QVariantMap screen READ screen NOTIFY changed)
    /// The chosen output, see `target()`.
    Q_PROPERTY(QVariantMap target READ target NOTIFY changed)
    /// [{text, quiet, action}]; action: "", "cover", "ndi"
    Q_PROPERTY(QVariantList problems READ problems NOTIFY changed)
    /// Which settings of an output are open, the same for every screen: hardware, colour, corners, alpha.
    Q_PROPERTY(QString tab READ tab WRITE setTab NOTIFY tabChanged)
public:
    explicit ScreensPage(ScreensModel *model);
    Rows *audience() { return &audienceRows; }
    Rows *stage() { return &stageRows; }
    Rows *outputs() { return &outputRows; }
    QVariantMap screen() const { return screenMap; }
    QVariantMap target() const { return targetMap; }
    QVariantList problems() const { return problemList; }
    const QString &tab() const { return openTab; }
    void setTab(const QString &t) { if (t == openTab) return; openTab = t; emit tabChanged(); }

    std::optional<ScreenSpec> selected() const;
    /// The output chosen in the picture.
    int output() const;
    Q_INVOKABLE void choose(const QString &screen);
    Q_INVOKABLE void chooseOutput(int index);
    /// Changes one value of the chosen screen or output, by its name in `screen` or `target`.
    Q_INVOKABLE void put(const QString &field, const QVariant &value);
    Q_INVOKABLE void resetColours();
    Q_INVOKABLE void resetCorners();
    /// Drags a corner to a place in the box, as fractions of it. Each corner stays in its own quarter, so the picture can never fold over.
    Q_INVOKABLE void moveCorner(int corner, double x, double y);
    Q_INVOKABLE void move(const QString &screen, int by);
    Q_INVOKABLE void duplicate(const QString &screen);
    Q_INVOKABLE void remove(const QString &screen);
    Q_INVOKABLE void editLayout();
    Q_INVOKABLE void solve(const QString &action);
    /// Boxes for the outputs in this much room: copies side by side, parts of one picture where they belong in it.
    Q_INVOKABLE QVariantList frames(double width, double height) const;
    static QList<QRectF> frames(const ScreenSpec &s, const QSizeF &room);
signals:
    void changed();
    void tabChanged();
    /// The user wants this screen deleted: ask first.
    void askDelete(const QString &screen, const QString &name);
private:
    void refresh();
    void addMenus();
    void editScreen(const std::function<void(ScreenSpec &)> &change);
    void editTarget(const std::function<void(OutputTarget &)> &change);
    void sendTo(const Destination &d);
    void place(const ProRect &part);
    void resize(int outputs);
    void arrange(ScreenSpec::Arrangement::Type type);
    bool isOwnFormat(const ScreenSpec &s, const OutputTarget &t) const;
    QString signalName(const OutputTarget &t) const;
    QString signalText(const ScreenSpec &s) const;
    QVariantMap describe(const ScreenSpec &s) const;
    QVariantMap describeTarget(const ScreenSpec &s) const;
    ScreensModel *model;
    Rows audienceRows, stageRows, outputRows;
    QVariantMap screenMap, targetMap;
    QVariantList problemList;
    QString openTab = QStringLiteral("hardware");
    int chosenOutput = 0;
};

} // namespace amvon::setup
