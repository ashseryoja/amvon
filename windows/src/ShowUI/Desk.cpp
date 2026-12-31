#include "Desk.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <memory>

namespace amvon::desk {
static std::unique_ptr<QMimeData> own;
const QMimeData *copied() { return own ? own.get() : QGuiApplication::clipboard()->mimeData(); }
void copy(QMimeData *data) { if (own) own.reset(data); else QGuiApplication::clipboard()->setMimeData(data); }
void useOwnClipboard() { own = std::make_unique<QMimeData>(); }
} // namespace amvon::desk
