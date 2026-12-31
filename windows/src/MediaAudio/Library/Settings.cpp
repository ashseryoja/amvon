#include "Settings.h"
#include <QRegularExpression>
#include <QStandardPaths>
#include <cmath>

namespace amvon {

const QList<EffectPreset> &EffectPreset::builtIn()
{
    static const QList<EffectPreset> all = [] {
        QList<EffectPreset> l;
        const auto add = [&](const char *name, auto change) { EffectPreset p; p.name = QString::fromLatin1(name); change(p.effects); l.append(p); };
        add("Calm behind text", [](auto &e) { e.brightness = -0.22; e.saturation = 0.85; e.blur = 0.12; });
        add("Dim", [](auto &e) { e.brightness = -0.35; });
        add("Warm evening", [](auto &e) { e.tint = {0.95, 0.6, 0.3}; e.tintAmount = 0.35; e.contrast = 1.05; });
        add("Deep sea", [](auto &e) { e.tint = {0.1, 0.5, 0.7}; e.tintAmount = 0.6; e.brightness = -0.1; });
        add("Black and white", [](auto &e) { e.monochrome = 1; e.contrast = 1.08; });
        add("Old photo", [](auto &e) { e.sepia = 0.8; e.vignette = 0.6; });
        add("Soft focus", [](auto &e) { e.blur = 0.35; e.brightness = 0.05; });
        add("Spotlight", [](auto &e) { e.vignette = 1; });
        return l;
    }();
    return all;
}

QString RecordingSettings::folderPath() const { return folder ? files::standard(*folder) : files::standard(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + QStringLiteral("/Amvon")); }
QSize RecordingSettings::size(const ProSize &s) const
{
    const double h = height > 0 ? height : s.height, w = h * s.width / std::max(s.height, 1.0);
    return {std::max(2, int(std::lround(w / 2)) * 2), std::max(2, int(std::lround(h / 2)) * 2)};
}
double RecordingSettings::bitsPerSecond(const QSize &s) const
{
    const double pixels = double(s.width()) * s.height() * frameRate;
    if (megabits > 0) return megabits * 1e6;
    return usedCodec() == Codec::Hevc ? std::max(1e6, pixels * 0.1) : std::max(1.5e6, pixels * 0.16);
}

QString web::title(WebSearch s) { return s == WebSearch::YouTube ? QStringLiteral("YouTube") : QStringLiteral("Google"); }
QUrl web::home(WebSearch s) { return QUrl(s == WebSearch::YouTube ? QStringLiteral("https://www.youtube.com/") : QStringLiteral("https://www.google.com/")); }
QUrl web::results(WebSearch s, const QString &words)
{
    const QString q = QString::fromLatin1(QUrl::toPercentEncoding(words));
    return QUrl((s == WebSearch::YouTube ? QStringLiteral("https://www.youtube.com/results?search_query=") : QStringLiteral("https://www.google.com/search?q=")) + q, QUrl::StrictMode);
}
std::optional<QUrl> web::url(WebSearch s, const QString &typed)
{
    const QString t = typed.trimmed();
    if (t.isEmpty()) return std::nullopt;
    static const QRegularExpression space(QStringLiteral("\\s")), known(QStringLiteral("^https?://"), QRegularExpression::CaseInsensitiveOption), scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]*:(//|[^0-9/])")), ends(QStringLiteral("[/?#:]"));
    if (t.contains(space)) return results(s, t);
    if (t.contains(known)) { const QUrl u(t); return u.isValid() && !u.host().isEmpty() ? std::optional(u) : std::nullopt; }
    if (t.contains(scheme)) return std::nullopt;
    const QString host = t.section(ends, 0, 0).toLower();
    const auto parts = host.split(u'.');
    const bool isNumber = parts.size() == 4 && std::all_of(parts.begin(), parts.end(), [](const QString &p) { bool ok = false; const int n = p.toInt(&ok); return ok && n >= 0 && n < 256; });
    if (host == QStringLiteral("localhost") || isNumber) return QUrl(QStringLiteral("http://") + t);
    if (parts.size() > 1 && !parts.contains(QString()) && parts.last().size() > 1 && std::all_of(parts.last().begin(), parts.last().end(), [](QChar c) { return c.isLetter(); })) return QUrl(QStringLiteral("https://") + t);
    return results(s, t);
}

SettingsBox::SettingsBox(Workspace *w) : store(*w, QStringLiteral("media-settings")), presetStore(*w, QStringLiteral("effect-presets")), here(*w, QStringLiteral("media-devices-windows"))
{
    if (!store.items().isEmpty()) now = store.items().first();
    connect(&presetStore, &StoreBase::changed, this, &SettingsBox::presetsChanged);
    connect(&store, &StoreBase::replaced, this, [this] { now = store.items().value(0); emit changed(); });
    connect(&here, &StoreBase::replaced, this, &SettingsBox::changed);
}

} // namespace amvon
