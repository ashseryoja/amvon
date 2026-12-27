#include "Fonts.h"
#include "Core/KeyShortcut.h"
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QJsonObject>
#include <QKeyEvent>
#include <QPainter>
#include <QSettings>
#include <QSvgRenderer>
#include <cmath>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace amvon {

static QString displayFamily, textFamily;
void Fonts::load()
{
    const int id = QFontDatabase::addApplicationFont(QStringLiteral(":/amvon/fonts/Unbounded.ttf"));
    displayFamily = QFontDatabase::applicationFontFamilies(id).value(0);
    const auto has = [](const char *n) { return QFontDatabase::families().contains(QLatin1String(n)); };
    // The variable family of Windows 11 has optical sizes and light weights; Windows 10 has the older one.
    textFamily = has("Garet") ? QStringLiteral("Garet") : has("Segoe UI Variable Text") ? QStringLiteral("Segoe UI Variable Text") : has("Segoe UI") ? QStringLiteral("Segoe UI") : QGuiApplication::font().family();
    QFont f(textFamily);
    f.setPixelSize(13);
    QGuiApplication::setFont(f);
}
Fonts::Fonts(QObject *parent) : QObject(parent) { colors = QSettings().value(QStringLiteral("recentColors")).toList(); }
QString Fonts::display() { return displayFamily; }
QString Fonts::text() { return textFamily; }
QString Fonts::windowSigns()
{
    static const QString f = QFontDatabase::hasFamily(QStringLiteral("Segoe Fluent Icons")) ? QStringLiteral("Segoe Fluent Icons") : QStringLiteral("Segoe MDL2 Assets");
    return f;
}
QString Fonts::mono()
{
#ifdef Q_OS_WIN
    return QStringLiteral("Consolas");
#else
    return QStringLiteral("Menlo");
#endif
}
bool Fonts::still()
{
    static const bool s = [] {
        if (qEnvironmentVariableIsSet("AMVON_STILL")) return true;
#ifdef Q_OS_WIN
        BOOL animated = TRUE;
        return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animated, 0) && !animated;
#else
        return false;
#endif
    }();
    return s;
}
QString Fonts::mainKey()
{
#ifdef Q_OS_MACOS
    return QStringLiteral("⌘");
#else
    return QStringLiteral("Ctrl+");
#endif
}
void Fonts::remember(const QColor &c)
{
    const QString n = c.name(QColor::HexRgb);
    colors.removeAll(n);
    colors.prepend(n);
    while (colors.size() > 5) colors.removeLast();
    QSettings().setValue(QStringLiteral("recentColors"), colors);
    emit recentColorsChanged();
}
bool Fonts::recording() const { return KeyShortcut::isRecording; }
void Fonts::setRecording(bool v) { if (v == KeyShortcut::isRecording) return; KeyShortcut::isRecording = v; emit recordingChanged(); }
QVariant Fonts::shortcut(int key, int modifiers, int scan) const
{
    const QKeyEvent e(QEvent::KeyPress, key, Qt::KeyboardModifiers(modifiers), quint32(scan), 0, 0);
    const KeyShortcut s(e);
    return s.isAllowed() ? QVariant(s.toJson().toObject().toVariantMap()) : QVariant::fromValue(nullptr);
}
QString Fonts::shortcutTitle(const QVariant &v) const { KeyShortcut s; return s.fromJson(QJsonValue(QJsonObject::fromVariantMap(v.toMap()))) ? s.title() : QString(); }

QImage SymbolProvider::draw(const QString &name, const QColor &color, int pixels)
{
    pixels = qBound(1, pixels, 1024);
    QImage image(pixels, pixels, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QFile f(QStringLiteral(":/amvon/symbols/") + name + QStringLiteral(".svg"));
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    if (!f.open(QIODevice::ReadOnly)) {
        qWarning("Amvon: there is no icon named %s", qPrintable(name));
        p.setPen(QPen(color, pixels / 14.0, Qt::DotLine));
        p.drawEllipse(QRectF(pixels * 0.2, pixels * 0.2, pixels * 0.6, pixels * 0.6));
        return image;
    }
    // The strength of the ink applies to the whole drawing, so that crossing lines do not add up.
    p.setOpacity(color.alphaF());
    QImage plain(image.size(), image.format());
    plain.fill(Qt::transparent);
    { QPainter q(&plain); q.setRenderHint(QPainter::Antialiasing); QSvgRenderer(f.readAll().replace("#fff", color.name(QColor::HexRgb).toLatin1())).render(&q, QRectF(0, 0, pixels, pixels)); }
    p.drawImage(0, 0, plain);
    return image;
}
QImage SymbolProvider::requestImage(const QString &id, QSize *size, const QSize &wanted)
{
    const auto cut = id.lastIndexOf(u'/');
    const int px = wanted.width() > 0 ? wanted.width() : 24;
    if (size) *size = {px, px};
    return draw(id.left(cut), QColor(QUrl::fromPercentEncoding(id.mid(cut + 1).toLatin1())), px);
}
QImage GroundProvider::requestImage(const QString &id, QSize *size, const QSize &)
{
    if (id == u"checker") {
        QImage c(16, 16, QImage::Format_RGB32);
        for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x) c.setPixel(x, y, (x / 8 + y / 8) % 2 ? qRgb(58, 58, 58) : qRgb(80, 80, 80));
        if (size) *size = c.size();
        return c;
    }
    // Two soft lights, with a little noise so that such dark steps do not show as bands.
    QImage g(480, 288, QImage::Format_RGB32);
    quint32 seed = 7;
    for (int y = 0; y < g.height(); ++y)
        for (int x = 0; x < g.width(); ++x) {
            const double u = x * 3.0, v = y * 3.0;
            const double a = 0.05 * qMax(0.0, 1 - std::hypot(u - 0.78 * 1440, v - 0.05 * 860) / 760), b = 0.03 * qMax(0.0, 1 - std::hypot(u - 0.12 * 1440, v - 0.95 * 860) / 620);
            seed = seed * 1664525u + 1013904223u;
            const int s = qBound(0, int((a + b) * 255 + double(seed >> 24) / 256.0), 255);
            g.setPixel(x, y, qRgb(s, s, s));
        }
    if (size) *size = g.size();
    return g;
}

} // namespace amvon
