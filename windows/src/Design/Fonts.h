#pragma once
#include <QObject>
#include <QQuickImageProvider>
#include <QVariant>
#include <qqmlregistration.h>

namespace amvon {

/// Things the interface needs from the system: fonts, motion, shortcuts, recent colours. In QML: `Fonts`.
class Fonts : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString display READ display CONSTANT)
    Q_PROPERTY(QString text READ text CONSTANT)
    Q_PROPERTY(QString mono READ mono CONSTANT)
    /// The signs Windows itself draws on its window buttons.
    Q_PROPERTY(QString windowSigns READ windowSigns CONSTANT)
    /// The system asks for less motion.
    Q_PROPERTY(bool still READ still CONSTANT)
    /// How the main modifier is written before a letter: "Ctrl+" or "⌘".
    Q_PROPERTY(QString main READ mainKey CONSTANT)
    Q_PROPERTY(QVariantList recentColors READ recentColors NOTIFY recentColorsChanged)
    /// True while a shortcut is being typed in, so that none is carried out.
    Q_PROPERTY(bool recording READ recording WRITE setRecording NOTIFY recordingChanged)
public:
    explicit Fonts(QObject *parent = nullptr);
    /// Loads the bundled font. Called once at the start, before any window.
    static void load();
    static QString display();
    static QString text();
    static QString mono();
    static QString windowSigns();
    static bool still();
    static QString mainKey();
    QVariantList recentColors() const { return colors; }
    Q_INVOKABLE void remember(const QColor &c);
    bool recording() const;
    void setRecording(bool v);
    /// {keyCode, modifiers} for a pressed key, or null when it cannot be a shortcut.
    Q_INVOKABLE QVariant shortcut(int key, int modifiers, int scan) const;
    Q_INVOKABLE QString shortcutTitle(const QVariant &shortcut) const;
signals:
    void recentColorsChanged();
    void recordingChanged();
private:
    QVariantList colors;
};

/// "image://symbol/<name>/<colour>": our icons, drawn at the size asked for.
class SymbolProvider : public QQuickImageProvider {
public:
    SymbolProvider() : QQuickImageProvider(Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &wanted) override;
    static QImage draw(const QString &name, const QColor &color, int pixels);
};
/// "image://ground/main": the light behind the panels; "image://ground/checker".
class GroundProvider : public QQuickImageProvider {
public:
    GroundProvider() : QQuickImageProvider(Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &wanted) override;
};

} // namespace amvon
