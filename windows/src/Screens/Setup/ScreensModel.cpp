#include "ScreensModel.h"
#include "Render/LiveValues.h"
#include "Render/SlideParts.h"
#include <QLocale>
#include <QJSEngine>
#include <QPointer>

namespace amvon::setup {

static QPointer<ScreensModel> theOne;
ScreensModel *ScreensModel::instance() { return theOne; }
ScreensModel *ScreensModel::create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(theOne, QJSEngine::CppOwnership); return theOne; }

ScreensModel::ScreensModel(AppContext *c, OutputController *o, LookController *l, Store<ScreensPreferences> *p, QObject *parent) : QObject(parent), context(c), outputs(o), lookController(l), preferences(p)
{
    theOne = this;
    // Offered once; deleting them all is respected.
    if (!settings().hasStartingLayouts) {
        editSettings([](auto &s) { s.hasStartingLayouts = true; });
        if (c->workspace()->stageLayouts.items().isEmpty()) c->workspace()->stageLayouts.set(StageValues::builtIn());
    }
    connect(p, &StoreBase::changed, this, &ScreensModel::settingsChanged);
    connect(o, &OutputController::identifyingChanged, this, &ScreensModel::identifyingChanged);
    screensPage = std::make_unique<ScreensPage>(this);
    looksPage = std::make_unique<LooksPage>(this);
    stagePage = std::make_unique<StagePage>(this);
    masksPage = std::make_unique<MasksPage>(this);
}
ScreensModel::~ScreensModel() = default;
QVariantMap ScreensModel::speed() const
{
    const auto s = RenderStatistics::summary();
    const QString none = QStringLiteral("Nothing drawn yet");
    const auto ms = [](double v) { return QLocale(QLocale::English).toString(v, 'f', 1); };
    return {{QStringLiteral("draw"), s.count ? ms(s.slowestDraw) + QStringLiteral(" ms, in the background") : none},
            {QStringLiteral("main"), s.count ? ms(s.slowestMain) + QStringLiteral(" ms of a 16.7 ms frame") : none},
            {QStringLiteral("isLate"), s.count && s.slowestMain > 16.7}};
}
void ScreensModel::open(const QString &s) { setSection(s); context->ui()->openWindow(QStringLiteral("screens")); }

QString ScreensModel::free(const QString &base, const QStringList &used)
{
    QString n = base;
    for (int i = 2; used.contains(n); ++i) n = QStringLiteral("%1 %2").arg(base).arg(i);
    return n;
}
QStringList ScreensModel::screenNames() const { QStringList l; for (const auto &s : context->workspace()->screens.items()) l.append(s.name); return l; }
QString ScreensModel::freeSignalName() const
{
    QStringList used;
    for (const auto &s : context->workspace()->screens.items()) for (const auto &t : s.outputs) if (isNDI(t)) used.append(t.kind.name);
    return free(QStringLiteral("Amvon"), used);
}
QUuid ScreensModel::addScreen(bool isStage)
{
    ScreenSpec s;
    s.name = free(isStage ? QStringLiteral("Stage") : QStringLiteral("Audience"), screenNames());
    s.isStage = isStage;
    context->workspace()->screens.edit([&](QList<ScreenSpec> &l) { l.append(s); });
    return s.id;
}
QUuid ScreensModel::addScreen(bool isStage, const Destination &to, const ScreenSpec::Arrangement &a, const std::optional<ProSize> &size)
{
    ScreenSpec s;
    s.name = free(to.kind == Destination::Kind::NDI ? QStringLiteral("NDI signal") : isStage ? QStringLiteral("Stage") : QStringLiteral("Audience"), screenNames());
    s.isStage = isStage;
    if (a.type != ScreenSpec::Arrangement::Type::Single) {
        if (a.type == ScreenSpec::Arrangement::Type::Mirror) s.outputs.append(OutputTarget());
        rearrange(s, a);
    }
    if (size) fill(s, *size);
    send(s, 0, to);
    screen = s.id;
    context->workspace()->screens.edit([&](QList<ScreenSpec> &l) { l.append(s); });
    return s.id;
}
std::optional<QUuid> ScreensModel::duplicateScreen(const QUuid &id)
{
    auto *ws = context->workspace();
    const auto i = ws->screens.indexOf(id);
    if (i < 0) return std::nullopt;
    auto s = ws->screens.items()[i];
    s.id = QUuid::createUuid();
    s.name = free(s.name + QStringLiteral(" copy"), screenNames());
    for (auto &t : s.outputs) { t.kind = {}; t.displayUUID.reset(); }
    const auto copy = [&](LookSpec &l) { if (l.screens.contains(id)) l.screens.insert(s.id, l.screens.value(id)); };
    ws->looks.edit([&](QList<LookSpec> &l) { for (auto &x : l) copy(x); });
    if (auto e = context->live()->editedLook()) { copy(*e); context->live()->setEditedLook(e); }
    ws->screens.edit([&](QList<ScreenSpec> &l) { l.insert(i + 1, s); });
    return s.id;
}
void ScreensModel::deleteScreen(const QUuid &id)
{
    auto *ws = context->workspace();
    outputs->setPattern(std::nullopt, id);
    ws->screens.edit([&](QList<ScreenSpec> &l) { l.removeIf([&](const ScreenSpec &s) { return s.id == id; }); });
    ws->looks.edit([&](QList<LookSpec> &l) { for (auto &x : l) x.screens.remove(id); });
    if (auto e = context->live()->editedLook()) { e->screens.remove(id); context->live()->setEditedLook(e); }
}
void ScreensModel::moveScreen(const QUuid &id, int by)
{
    const auto *s = context->workspace()->screens.find(id);
    if (!s) return;
    const bool stage = s->isStage;
    moveItem<ScreenSpec>(context->workspace()->screens, id, by, [stage](const ScreenSpec &x) { return x.isStage == stage; });
}

} // namespace amvon::setup
