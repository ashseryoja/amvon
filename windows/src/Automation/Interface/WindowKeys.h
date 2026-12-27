#pragma once
#include "Core/Feature.h"
#include <QQuickItem>

namespace amvon {

/// Shortcuts that belong to a page: while its window is in front they come before those of the menus, so that Ctrl+Z undoes here and not in the open presentation.
/// `WindowKeys { keys: ["Ctrl+N"]; onPressed: key => root.add() }`
class WindowKeys : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QStringList keys MEMBER keys NOTIFY keysChanged)
public:
    explicit WindowKeys(QQuickItem *parent = nullptr);
    ~WindowKeys() override;
    /// The window in front. Replaced in tests.
    static std::function<QWindow *()> front;
signals:
    void keysChanged();
    void pressed(const QString &key);
protected:
    void componentComplete() override;
private:
    static bool take(const KeyShortcut &s, bool typing);
    QStringList keys;
    static QList<WindowKeys *> all;
};

} // namespace amvon
