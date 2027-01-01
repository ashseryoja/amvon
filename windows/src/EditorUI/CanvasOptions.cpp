#include "CanvasOptions.h"
#include <QCoreApplication>
#include <QJSEngine>
#include <QPointer>
#include <QSettings>

namespace amvon::editor {

CanvasOptions::CanvasOptions(QObject *parent, bool kept) : QObject(parent), kept(kept)
{
    if (!kept) return;
    const QSettings s;
    const auto on = [&](const char *key, bool v) { return s.value(QStringLiteral("editor/") + QLatin1String(key), v).toBool(); };
    grid = on("grid", false); snap = on("snaps", true); rulers = on("rulers", true); guides = on("guides", true); safe = on("safeArea", false);
    if (const double g = s.value(QStringLiteral("editor/gridStep"), 60).toDouble(); g >= 2) step = g;
}
void CanvasOptions::store(const char *key, const QVariant &v) { if (kept) QSettings().setValue(QStringLiteral("editor/") + QLatin1String(key), v); }
CanvasOptions *CanvasOptions::shared()
{
    static QPointer<CanvasOptions> one;
    if (!one) { one = new CanvasOptions(QCoreApplication::instance(), true); QJSEngine::setObjectOwnership(one, QJSEngine::CppOwnership); }
    return one;
}
CanvasOptions *CanvasOptions::create(QQmlEngine *, QJSEngine *) { return shared(); }

} // namespace amvon::editor
