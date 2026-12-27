#include "OutputPlan.h"
#include <cmath>

namespace amvon {

using Type = ScreenSpec::Arrangement::Type;

QString OutputPlan::Problem::text() const
{
    switch (kind) {
    case Kind::Disconnected: return QStringLiteral("“%1” is not connected. “%2” comes back by itself when it is.").arg(name, screen);
    case Kind::CoversOperator: return QStringLiteral("You work on “%1”. Amvon asks before “%2” covers it.").arg(name, screen);
    case Kind::NeedsNDI: return QStringLiteral("“%1” is an NDI signal. This computer has no NDI library yet: it comes with the free NDI Tools.").arg(screen);
    case Kind::SameName: return QStringLiteral("“%1” and “%2” have the same NDI name. Give one of them another.").arg(screen, name);
    case Kind::NeedsSDK: return QStringLiteral("“%1” is set to %2, which Amvon cannot send yet.").arg(screen, name);
    case Kind::NotAssigned: return QStringLiteral("“%1” has no output yet.").arg(screen);
    case Kind::Taken: return QStringLiteral("“%1” and “%2” use the same part of one display.").arg(screen, name);
    }
    return {};
}

OutputPlan OutputPlan::make(const QList<ScreenSpec> &screens, const QList<DisplayInfo> &displays, bool audience, bool stage, const QSet<quint32> &occupied, const QSet<quint32> &allowed, bool ndi)
{
    OutputPlan plan;
    for (const auto &s : screens) {
        if (!(s.isStage ? stage : audience)) continue;
        const auto parts = regions(s);
        for (const auto &r : parts) {
            const auto &t = s.outputs[r.index];
            const Key key{s.id, r.index};
            const QString title = parts.size() > 1 ? s.name + u' ' + QString::number(r.index + 1) : s.name;
            Item item{key, {}, title, s.isStage, r.region, s.size, r.blend, t};
            const auto fail = [&](Problem::Kind k, const QString &name = {}, quint32 display = 0) { plan.problems.append({key, title, k, name, display}); };
            const auto other = [&](auto same) -> const Item * { for (const auto &i : std::as_const(plan.items)) if (same(i)) return &i; return nullptr; };
            switch (t.kind.type) {
            case OutputTarget::Kind::Type::None: fail(Problem::Kind::NotAssigned); break;
            case OutputTarget::Kind::Type::NDI:
                if (!ndi) { fail(Problem::Kind::NeedsNDI); break; }
                // One computer cannot send two signals of one name.
                if (const auto *o = other([&](const Item &i) { return isNDI(i.target) && i.target.kind.name == t.kind.name; })) { fail(Problem::Kind::SameName, o->title); break; }
                item.place.kind = Place::Kind::NDI;
                plan.items.append(item);
                break;
            case OutputTarget::Kind::Type::Syphon: fail(Problem::Kind::NeedsSDK, QStringLiteral("Syphon")); break;
            case OutputTarget::Kind::Type::Window: plan.items.append(item); break;
            case OutputTarget::Kind::Type::Display: {
                const auto d = displayOf(t, displays);
                if (!d) { fail(Problem::Kind::Disconnected, t.kind.name); break; }
                if (occupied.contains(d->id) && !allowed.contains(d->id)) { fail(Problem::Kind::CoversOperator, d->name, d->id); break; }
                const QRectF f = area(t, d->frame);
                if (const auto *o = other([&](const Item &i) { return i.place.kind == Place::Kind::Display && i.place.display.id == d->id && i.place.frame == f; })) fail(Problem::Kind::Taken, o->title);
                item.place = {Place::Kind::Display, *d, f};
                plan.items.append(item);
            }
            }
        }
    }
    return plan;
}

int outputCount(const ScreenSpec &s)
{
    const auto &a = s.arrangement;
    switch (a.type) {
    case Type::Single: break;
    case Type::Mirror: return qMax(1, int(s.outputs.size()));
    case Type::Grid: return qMax(1, a.rows) * qMax(1, a.columns);
    case Type::EdgeBlend: return qMax(2, int(s.outputs.size()));
    }
    return 1;
}
QList<OutputRegion> regions(const ScreenSpec &s)
{
    const auto &a = s.arrangement;
    const int n = qMin(int(s.outputs.size()), outputCount(s));
    QList<OutputRegion> l;
    for (int i = 0; i < n; ++i) {
        OutputRegion r{i, QRectF(0, 0, 1, 1), {}};
        if (a.type == Type::Grid) {
            const int rows = qMax(1, a.rows), columns = qMax(1, a.columns);
            r.region = QRectF(double(i % columns) / columns, double(i / columns) / rows, 1.0 / columns, 1.0 / rows);
        } else if (a.type == Type::EdgeBlend) {
            // Projectors side by side; `o` is the shared part of one projector's picture.
            const double o = qBound(0.0, a.overlap, 0.5), total = n - (n - 1) * o;
            r.region = QRectF(i * (1 - o) / total, 0, 1 / total, 1);
            r.blend = {i > 0 ? o : 0, i < n - 1 ? o : 0};
        }
        l.append(r);
    }
    return l;
}
static QRectF firstRegion(const ScreenSpec &s) { const auto r = regions(s); return r.isEmpty() ? QRectF(0, 0, 1, 1) : r.first().region; }
ProSize outputSize(const ScreenSpec &s) { const auto r = firstRegion(s); return {s.size.width * r.width(), s.size.height * r.height()}; }
void fill(ScreenSpec &s, const ProSize &one) { const auto r = firstRegion(s); s.size = {std::round(one.width / r.width()), std::round(one.height / r.height())}; }
void rearrange(ScreenSpec &s, const ScreenSpec::Arrangement &a) { const auto one = outputSize(s); s.arrangement = a; fitOutputs(s); fill(s, one); }
void fitOutputs(ScreenSpec &s) { while (s.outputs.size() < outputCount(s)) s.outputs.append(OutputTarget()); }

QRectF area(const OutputTarget &t, const QRectF &d)
{
    const auto &f = t.frame;
    const double w = qBound(0.02, f.width, 1.0), h = qBound(0.02, f.height, 1.0), x = qBound(0.0, f.x, 1 - w), y = qBound(0.0, f.y, 1 - h);
    return QRectF(d.x() + x * d.width(), d.y() + y * d.height(), w * d.width(), h * d.height()).toAlignedRect();
}

} // namespace amvon
