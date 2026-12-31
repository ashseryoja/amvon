#include "Model.h"
#include "Core/KeyShortcut.h"
#include "BibleModel.h"
#include "Interchange/ProPresenter/Import.h"
#include "Interchange/Report.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QQmlEngine>

using namespace Qt::StringLiterals;

namespace amvon {

static InterchangeModel *one = nullptr;

InterchangeModel::InterchangeModel(AppContext *c, QObject *parent) : QObject(parent), context(c), settings(*c->workspace(), u"interchange"_s, {InterchangeSettings()}), shelf(*c->workspace())
{
    one = this;
    if (settings.items().isEmpty()) settings.set({InterchangeSettings()});
    connect(&settings, &StoreBase::replaced, this, [this] { if (settings.items().isEmpty()) settings.set({InterchangeSettings()}); });
    connect(&settings, &StoreBase::changed, this, [this] { emit optionsChanged(); emit librariesChanged(); });
    connect(&ws(), &Workspace::librariesChanged, this, &InterchangeModel::librariesChanged);
    connect(&ws().screens, &StoreBase::changed, this, &InterchangeModel::screenChanged);
    bible = std::make_unique<BibleModel>(this);
}
InterchangeModel::~InterchangeModel()
{
    bible.reset();
    work::waitForAll();
    if (one == this) one = nullptr;
}
InterchangeModel *InterchangeModel::instance() { return one; }
InterchangeModel *InterchangeModel::create(QQmlEngine *, QJSEngine *) { QQmlEngine::setObjectOwnership(one, QQmlEngine::CppOwnership); return one; }

QVariantMap InterchangeModel::optionMap() const
{
    auto o = options().toJson().toObject();
    // Nobody shows it, and it is long.
    auto s = o[u"scripture"].toObject(); s.remove(u"look"_s); o.insert(u"scripture"_s, s);
    return o.toVariantMap();
}
void InterchangeModel::set(const QString &path, const QVariant &value)
{
    auto o = options().toJson().toObject();
    const auto v = QJsonValue::fromVariant(value);
    auto put = [&v](QJsonObject &in, const QString &key) { if (v.isNull() || v.isUndefined()) in.remove(key); else in.insert(key, v); };
    if (const auto dot = path.indexOf(u'.'); dot > 0) { auto in = o[path.left(dot)].toObject(); put(in, path.mid(dot + 1)); o.insert(path.left(dot), in); } else put(o, path);
    InterchangeSettings s;
    if (s.fromJson(o)) settings.set({s});
}
QVariantMap InterchangeModel::screen() const
{
    for (const auto &s : ws().screens.items()) if (!s.isStage) return {{u"id"_s, text(s.id)}, {u"name"_s, s.name}, {u"aspect"_s, s.size.width / qMax(s.size.height, 1.0)}};
    return {};
}
QString InterchangeModel::keys(const QString &shortcut) const { return KeyShortcut::parse(shortcut).title(); }
QString InterchangeModel::counted(int n) const { return amvon::counted(n); }
QStringList InterchangeModel::libraries() const
{
    QStringList l;
    for (const auto &x : ws().libraries()) if (!x.isExternal || !propresenter::Source::contains(x.path)) l.append(x.name);
    return l;
}
QString InterchangeModel::library() const { const auto all = libraries(); return all.contains(options().library) ? options().library : all.value(0, u"Default"_s); }
std::optional<ThemeReference> InterchangeModel::lookTheme() const
{
    for (const auto &s : ws().screens.items()) if (!s.isStage) return context->look().screen(s.id).theme;
    return {};
}
std::optional<ProSlide> InterchangeModel::themeSlide(const std::optional<ThemeReference> &r) const
{
    if (!r) return {};
    const QFileInfo f(ws().themesPath() + u'/' + r->theme + u"/Theme"_s);
    for (const auto &k : std::as_const(kept)) if (k.reference == *r && k.size == f.size() && k.date == f.lastModified()) return k.slide;
    erase_if(kept, [&](const KeptTheme &k) { return k.reference == *r; });
    kept.prepend({*r, f.lastModified(), f.size(), ws().themeSlide(r)});
    if (kept.size() > 8) kept.resize(8);
    return kept.first().slide;
}
void InterchangeModel::loadThemes()
{
    const auto names = ws().themeNames();
    const QString folder = ws().themesPath();
    work::run(this, {}, [names, folder] {
        QVariantList out;
        for (const auto &n : names) {
            QFile f(folder + u'/' + n + u"/Theme"_s);
            if (!f.open(QIODevice::ReadOnly)) continue;
            const auto t = ProTheme::parse(f.readAll());
            if (!t) continue;
            QVariantList slides;
            int i = 0;
            for (const auto &s : t->slides) { ++i; slides.append(QVariantMap{{u"id"_s, s.id()}, {u"name"_s, s.name().isEmpty() ? u"Slide %1"_s.arg(i) : s.name()}}); }
            out.append(QVariantMap{{u"name"_s, n}, {u"title"_s, QFileInfo(n).fileName()}, {u"slides"_s, slides}});
        }
        return out;
    }, [this](const QVariantList &l) { if (l == themeList) return; themeList = l; emit themesChanged(); });
}
QString InterchangeModel::themeTitle(const QVariant &reference) const
{
    const auto r = reference.toMap();
    const QString theme = r[u"theme"_s].toString(), slide = r[u"slideID"_s].toString();
    if (theme.isEmpty()) return u"Plain"_s;
    for (const auto &t : themeList) {
        const auto m = t.toMap();
        if (m[u"name"_s].toString() != theme) continue;
        const auto slides = m[u"slides"_s].toList();
        for (const auto &s : slides) if (s.toMap()[u"id"_s].toString() == slide) return slides.size() > 1 ? m[u"title"_s].toString() + u" · "_s + s.toMap()[u"name"_s].toString() : m[u"title"_s].toString();
    }
    return themeList.isEmpty() ? QFileInfo(theme).fileName() : u"Plain"_s;
}
void InterchangeModel::setTheme(const QString &path, const QString &theme, const QString &slide)
{
    set(path, theme.isEmpty() ? QVariant() : json::write(ThemeReference{theme, slide}).toVariant());
}
void InterchangeModel::openInShow(const QString &path)
{
    QString error;
    auto *d = context->documents()->document(path, &error);
    if (!d) { context->ui()->notices()->post(error); return; }
    context->documents()->setCurrent(d);
    context->ui()->setMode(u"show"_s);
    context->ui()->openWindow(u"main"_s);
}

bool launch::runs() { return QCoreApplication::arguments().contains(u"--run"_s); }
QString launch::option(const char *name) { const auto a = QCoreApplication::arguments(); const auto i = a.indexOf(QLatin1String(name)); return i >= 0 ? a.value(i + 1) : QString(); }

} // namespace amvon
