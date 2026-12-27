#include "Pro.h"
#include <QHash>
#include <QUuid>

namespace amvon {

// Platform numbers of the format: they say which computer a file and its paths come from.
#ifdef Q_OS_WIN
static constexpr int kPlatform = 2;
#else
static constexpr int kPlatform = 1;
#endif

QString newProID() { return QUuid::createUuid().toString(QUuid::WithoutBraces).toUpper(); }
WireMessage uuidMessage(const QString &id) { WireMessage m; m.setString(1, id); return m; }
static WireMessage orEmpty(const std::optional<WireMessage> &m) { return m.value_or(WireMessage()); }
template<class T> static QList<WireMessage> raws(const QList<T> &l) { QList<WireMessage> r; r.reserve(l.size()); for (const auto &x : l) r.append(x.raw); return r; }
template<class T> static QList<T> wrapped(const QList<WireMessage> &l) { QList<T> r; r.reserve(l.size()); for (const auto &x : l) r.append(T(x)); return r; }
static QStringList ids(const QList<WireMessage> &l) { QStringList r; for (const auto &x : l) if (auto s = x.string(1)) r.append(*s); return r; }
static QList<WireMessage> idMessages(const QStringList &l) { QList<WireMessage> r; for (const auto &x : l) r.append(uuidMessage(x)); return r; }
static std::optional<qint64> unlessZero(int v) { return v == 0 ? std::nullopt : std::optional<qint64>(v); }
static std::optional<double> unlessNought(double v) { return v == 0 ? std::nullopt : std::optional(v); }
/// Numbers outside the list mean something newer than this app: treated as the first choice, and kept in the file.
template<class E> static E choice(const std::optional<qint64> &v, int last) { return v && *v >= 0 && *v <= last ? E(*v) : E(0); }

QString ProRecord::uuid(std::initializer_list<int> path, int field) const { const auto m = raw.at(path); return m ? m->string(field).value_or(QString()) : QString(); }

ProColor::ProColor(const WireMessage &m) : r(m.single(1).value_or(0)), g(m.single(2).value_or(0)), b(m.single(3).value_or(0)), a(m.single(4).value_or(0)) {}
WireMessage ProColor::raw() const
{
    WireMessage m;
    const double all[] = {r, g, b, a};
    for (int i = 0; i < 4; ++i) if (all[i] != 0) m.setSingle(i + 1, float(all[i]));
    return m;
}
QColor ProColor::color() const
{
    auto unit = [](double v) { return float(qBound(0.0, v, 1.0)); };
    return QColor::fromRgbF(unit(r), unit(g), unit(b), unit(a));
}
size_t qHash(const ProColor &c, size_t seed) noexcept { return qHashMulti(seed, c.r, c.g, c.b, c.a); }

// MARK: Presentation

ProPresentation::ProPresentation(const QString &name, const ProSize &size)
{
    raw.edit({1}, [](WireMessage &m) {
        m.setInt(1, kPlatform);
        m.edit({2}, [](WireMessage &v) { v.setInt(1, 26); });
        m.setInt(3, 1);
        m.edit({4}, [](WireMessage &v) { v.setInt(1, 21); });
    });
    raw.setMessage(2, uuidMessage(newProID()));
    raw.setString(3, name);
    raw.edit({8, 1}, [](WireMessage &m) { m.setSingle(4, 1); });
    raw.edit({9}, [](WireMessage &m) { m.setInt(3, 1); });
    const ProCue first = ProCue::blank(size);
    ProGroup group(QStringLiteral("Verse 1"), ProColor(0, 0.47, 0.8));
    group.setCueIDs({first.id()});
    groups = {group};
    cues = {first};
}
std::optional<ProPresentation> ProPresentation::parse(const QByteArray &data, QString *error)
{
    auto m = WireMessage::parse(data, error);
    if (!m) return std::nullopt;
    if (!m->has(2) && !m->has(13)) { if (error) *error = QStringLiteral("bad field"); return std::nullopt; }
    ProPresentation p;
    p.raw = std::move(*m);
    p.groups = wrapped<ProGroup>(p.raw.messages(12));
    p.cues = wrapped<ProCue>(p.raw.messages(13));
    p.arrangements = wrapped<ProArrangement>(p.raw.messages(11));
    return p;
}
QByteArray ProPresentation::encoded() const
{
    WireMessage m = raw;
    // Write back only what changed, so an untouched document keeps its exact bytes.
    if (const auto a = raws(arrangements); m.messages(11) != a) m.setMessages(11, a);
    if (const auto g = raws(groups); m.messages(12) != g) m.setMessages(12, g);
    if (const auto c = raws(cues); m.messages(13) != c) m.setMessages(13, c);
    return m.encoded();
}
bool ProPresentation::operator==(const ProPresentation &o) const
{
    // `raw` may still hold the lists as they were loaded; the lists of this object are what counts.
    auto rest = [](const ProPresentation &p) { QList<WireMessage::Field> r; for (const auto &f : p.raw.fields) if (f.number < 11 || f.number > 13) r.append(f); return r; };
    return groups == o.groups && cues == o.cues && arrangements == o.arrangements && rest(*this) == rest(o);
}
QString ProPresentation::id() const { return orEmpty(raw.message(2)).string(1).value_or(QString()); }
std::optional<QString> ProPresentation::selectedArrangementID() const { return orEmpty(raw.message(10)).string(1); }
void ProPresentation::setSelectedArrangementID(const std::optional<QString> &v) { raw.setMessage(10, v ? std::optional(uuidMessage(*v)) : std::nullopt); }
const ProCue *ProPresentation::cue(const QString &id) const { for (const auto &c : cues) if (sameID(c.id(), id)) return &c; return nullptr; }
ProCue *ProPresentation::cue(const QString &id) { for (auto &c : cues) if (sameID(c.id(), id)) return &c; return nullptr; }
QList<ProPresentation::Step> ProPresentation::sequence(const std::optional<QString> &arrangement) const
{
    QHash<QString, const ProCue *> byID;
    for (const auto &c : cues) { const QString k = c.id().toUpper(); if (!byID.contains(k)) byID.insert(k, &c); }
    const auto wanted = arrangement ? arrangement : selectedArrangementID();
    QList<ProGroup> order = groups;
    for (const auto &a : arrangements)
        if (wanted && a.id() == *wanted) {
            order.clear();
            for (const QString &id : a.groupIDs())
                for (const auto &g : groups) if (sameID(g.id(), id)) { order.append(g); break; }
            break;
        }
    QList<Step> r;
    for (const auto &g : order)
        for (const QString &id : g.cueIDs())
            if (const auto *c = byID.value(id.toUpper())) r.append({g, *c});
    return r;
}
void ProPresentation::setAnnouncement(bool v) { if (v != isAnnouncement()) raw.setInt(19, v ? std::optional<qint64>(1) : std::nullopt); }
bool ProPresentation::isAnnouncement(const QByteArray &file) { const auto m = WireMessage::parse(file); return m && m->integer(19) == 1; }

ProGroup::ProGroup(const QString &name, const ProColor &color)
{
    raw.edit({1}, [](WireMessage &m) { m.setMessage(1, uuidMessage(newProID())); m.setMessage(5, uuidMessage(newProID())); });
    setName(name);
    setColor(color);
}
void ProGroup::setId(const QString &v) { raw.edit({1}, [&](WireMessage &m) { m.setMessage(1, uuidMessage(v)); }); }
QString ProGroup::name() const { return orEmpty(raw.message(1)).string(2).value_or(QString()); }
void ProGroup::setName(const QString &v) { raw.edit({1}, [&](WireMessage &m) { m.setString(2, v); }); }
std::optional<ProColor> ProGroup::color() const { const auto m = raw.at({1, 3}); return m ? std::optional(ProColor(*m)) : std::nullopt; }
void ProGroup::setColor(const std::optional<ProColor> &v) { raw.edit({1}, [&](WireMessage &m) { m.setMessage(3, v ? std::optional(v->raw()) : std::nullopt); }); }
std::optional<int> ProGroup::hotKey() const { const auto m = raw.at({1, 4}); const auto k = m ? m->integer(1) : std::nullopt; return k ? std::optional(int(*k)) : std::nullopt; }
void ProGroup::setHotKey(std::optional<int> v) { raw.edit({1, 4}, [&](WireMessage &m) { m.setInt(1, v ? std::optional<qint64>(*v) : std::nullopt); }); }
QStringList ProGroup::cueIDs() const { return ids(raw.messages(2)); }
void ProGroup::setCueIDs(const QStringList &v) { raw.setMessages(2, idMessages(v)); }

ProArrangement::ProArrangement(const QString &name, const QStringList &groupIDs) { raw.setMessage(1, uuidMessage(newProID())); setName(name); setGroupIDs(groupIDs); }
QStringList ProArrangement::groupIDs() const { return ids(raw.messages(3)); }
void ProArrangement::setGroupIDs(const QStringList &v) { raw.setMessages(3, idMessages(v)); }

// MARK: Cue, actions

ProCue ProCue::blank(const ProSize &size)
{
    ProCue c;
    c.raw.setMessage(1, uuidMessage(newProID()));
    c.raw.setInt(5, 1);
    c.raw.setInt(12, 1);
    ProAction a(ProAction::Slide);
    a.setSlide(ProSlide(size));
    c.setActions({a});
    return c;
}
QList<ProAction> ProCue::actions() const { return wrapped<ProAction>(raw.messages(10)); }
void ProCue::setActions(const QList<ProAction> &v) { raw.setMessages(10, raws(v)); }
std::optional<ProSlide> ProCue::slide() const { for (const auto &a : actions()) if (auto s = a.slide()) return s; return std::nullopt; }
void ProCue::setSlide(const std::optional<ProSlide> &v)
{
    auto list = actions();
    for (auto &a : list) if (a.is(ProAction::Slide)) { a.setSlide(v); setActions(list); return; }
    if (v) { ProAction a(ProAction::Slide); a.setSlide(v); list.prepend(a); }
    setActions(list);
}
void ProCue::setScripture(bool v) { if (v != isScripture()) raw.setInt(50001, v ? std::optional<qint64>(1) : std::nullopt); }

ProAction::ProAction(Kind kind, const QString &name)
{
    raw.setMessage(1, uuidMessage(newProID()));
    if (!name.isEmpty()) raw.setString(2, name);
    raw.setInt(6, 1);
    raw.setInt(9, kind);
}
std::optional<ProSlide> ProAction::slide() const { if (typeCode() != Slide) return std::nullopt; const auto m = raw.at({23, 2}); return m ? std::optional(ProSlide(*m)) : std::nullopt; }
void ProAction::setSlide(const std::optional<ProSlide> &v) { raw.edit({23}, [&](WireMessage &m) { m.setMessage(2, v ? std::optional(v->raw) : std::nullopt); }); }
std::optional<ProMedia> ProAction::media() const { if (typeCode() != Media) return std::nullopt; const auto m = raw.at({20, 5}); return m ? std::optional(ProMedia(*m)) : std::nullopt; }
void ProAction::setMedia(const std::optional<ProMedia> &v) { raw.edit({20}, [&](WireMessage &m) { m.setMessage(5, v ? std::optional(v->raw) : std::nullopt); }); }
QList<ProAction::StageAssignment> ProAction::stageAssignments() const
{
    QList<StageAssignment> r;
    for (const auto &m : orEmpty(raw.message(27)).messages(4)) {
        const auto s = orEmpty(m.message(1)), l = orEmpty(m.message(2));
        r.append({orEmpty(s.message(1)).string(1).value_or(QString()), s.string(2).value_or(QString()), orEmpty(l.message(1)).string(1).value_or(QString()), l.string(2).value_or(QString())});
    }
    return r;
}

ProMedia::ProMedia(const QUrl &url, Content content, ProSize size)
{
    raw.setMessage(1, uuidMessage(newProID()));
    setUrl(url);
    const QString path = url.path();
    raw.edit({3}, [&](WireMessage &m) { m.setString(5, path.mid(path.lastIndexOf(u'.') + 1)); m.setInt(6, 1); });
    const auto file = raw.message(2);
    auto pixels = [&](WireMessage &m) { m.setReal(1, size.width); m.setReal(2, size.height); };
    auto place = [&](WireMessage &m) { m.setMessage(1, file); };
    switch (content) {
    case Content::Audio: raw.edit({4, 3}, place); break;
    case Content::Image: raw.edit({5, 1, 5}, pixels); raw.edit({5, 2}, place); break;
    case Content::Video: raw.edit({6, 1, 5}, pixels); raw.edit({6, 5}, place); break;
    case Content::Unknown: break;
    }
}
std::optional<QUrl> ProMedia::url() const
{
    const auto s = orEmpty(raw.message(2)).string(1);
    if (!s || s->isEmpty()) return std::nullopt;
    // Bare paths appear too, and on Windows "C:\…" would otherwise pass for an address with the scheme "c".
    if (s->startsWith(u'/') || (s->size() > 1 && s->at(1) == u':') || s->startsWith(QLatin1String("\\\\"))) return QUrl::fromLocalFile(*s);
    const QUrl u(*s);
    return u.isValid() ? u : QUrl::fromLocalFile(*s);
}
void ProMedia::setUrl(const QUrl &u) { raw.edit({2}, [&](WireMessage &m) { m.setString(1, QString::fromLatin1(u.toEncoded())); m.setInt(3, kPlatform); }); }
std::optional<QString> ProMedia::relativePath() const { return orEmpty(raw.at({2, 4})).string(2); }
int ProMedia::relativeRoot() const { return int(orEmpty(raw.at({2, 4})).integer(1).value_or(0)); }

// MARK: Slide, elements

ProSlide::ProSlide(const ProSize &size)
{
    raw.edit({1}, [](WireMessage &m) { m.edit({5}, [](WireMessage &c) { c.setSingle(4, 1); }); m.setMessage(7, uuidMessage(newProID())); });
    setSize(size);
}
std::optional<ProSlide> ProSlide::parse(const QByteArray &d) { auto m = WireMessage::parse(d); return m ? std::optional(ProSlide(std::move(*m))) : std::nullopt; }
void ProSlide::setId(const QString &v) { raw.edit({1}, [&](WireMessage &m) { m.setMessage(7, uuidMessage(v)); }); }
ProSize ProSlide::size() const { const auto m = orEmpty(raw.at({1, 6})); return {m.real(1).value_or(1920), m.real(2).value_or(1080)}; }
void ProSlide::setSize(const ProSize &v) { raw.edit({1, 6}, [&](WireMessage &m) { m.setReal(1, v.width); m.setReal(2, v.height); }); }
bool ProSlide::drawsBackground() const { return orEmpty(raw.message(1)).boolean(4); }
void ProSlide::setDrawsBackground(bool v) { raw.edit({1}, [&](WireMessage &m) { m.setBool(4, v); }); }
ProColor ProSlide::background() const { const auto m = raw.at({1, 5}); return m ? ProColor(*m) : ProColor::black(); }
void ProSlide::setBackground(const ProColor &v) { raw.edit({1}, [&](WireMessage &m) { m.setMessage(5, v.raw()); }); }
QList<ProElement> ProSlide::elements() const { return wrapped<ProElement>(orEmpty(raw.message(1)).messages(1)); }
void ProSlide::setElements(const QList<ProElement> &v) { raw.edit({1}, [&](WireMessage &m) { m.setMessages(1, raws(v)); }); }
std::optional<QByteArray> ProSlide::notesRTF() const { return orEmpty(raw.message(2)).data(1); }
void ProSlide::setNotesRTF(const std::optional<QByteArray> &v) { raw.edit({2}, [&](WireMessage &m) { m.setData(1, v); }); }

ProShadow ProShadow::from(const WireMessage &m)
{
    const auto c = m.message(5);
    return {m.real(2).value_or(0), m.real(3).value_or(0), m.real(4).value_or(0), m.real(6).value_or(0), c ? ProColor(*c) : ProColor::black()};
}
void ProShadow::write(WireMessage &m) const { m.setReal(2, angle); m.setReal(3, offset); m.setReal(4, blur); m.setMessage(5, color.raw()); m.setReal(6, opacity); }

ProElement::ProElement(const QString &name, const ProRect &frame, const std::optional<QByteArray> &rtf)
{
    raw.edit({1}, [](WireMessage &g) {
        g.setMessage(1, uuidMessage(newProID()));
        g.setReal(5, 1);
        g.edit({8}, [](WireMessage &p) {
            p.setInt(1, 1);
            QList<WireMessage> points;
            const double corners[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            for (const auto &c : corners) {
                WireMessage pt;
                for (int i = 1; i <= 3; ++i) pt.edit({i}, [&](WireMessage &m) { m.setReal(1, c[0]); m.setReal(2, c[1]); });
                points.append(pt);
            }
            p.setMessages(2, points);
            p.edit({3}, [](WireMessage &m) { m.setInt(1, 1); });
        });
        g.edit({9}, [](WireMessage &m) { m.setMessage(1, ProColor(0.2, 0.5, 0.9).raw()); });
        g.edit({10}, [](WireMessage &m) { m.setReal(2, 3); m.setMessage(3, ProColor::white().raw()); });
        g.edit({11}, [](WireMessage &m) { ProShadow().write(m); });
        g.edit({12}, [](WireMessage &m) { m.setReal(2, 0.05); });
    });
    setName(name);
    setFrame(frame);
    // Only text is marked as text: ProPresenter shows a "Text" hint inside anything else that carries the mark.
    if (rtf) {
        raw.setInt(4, 3);
        setRtf(rtf);
        setVerticalAlignment(VerticalAlignment::Middle);
        raw.edit({1, 13}, [](WireMessage &m) { m.setInt(9, 1); });
    }
}
#define EDIT(path, code) raw.edit(path, [&](WireMessage &m) { code; })
#define P(...) {__VA_ARGS__}
void ProElement::setId(const QString &v) { EDIT(P(1), m.setMessage(1, uuidMessage(v))); }
QString ProElement::name() const { return g().string(2).value_or(QString()); }
void ProElement::setName(const QString &v) { EDIT(P(1), m.setString(2, v.isEmpty() ? std::nullopt : std::optional(v))); }
ProRect ProElement::frame() const
{
    const auto b = orEmpty(g().message(3)), o = orEmpty(b.message(1)), s = orEmpty(b.message(2));
    return {o.real(1).value_or(0), o.real(2).value_or(0), s.real(1).value_or(0), s.real(2).value_or(0)};
}
void ProElement::setFrame(const ProRect &v)
{
    raw.edit({1, 3}, [&](WireMessage &b) {
        b.edit({1}, [&](WireMessage &m) { m.setReal(1, unlessNought(v.x)); m.setReal(2, unlessNought(v.y)); });
        b.edit({2}, [&](WireMessage &m) { m.setReal(1, v.width); m.setReal(2, v.height); });
    });
}
void ProElement::setRotation(double v) { EDIT(P(1), m.setReal(4, unlessNought(v))); }
void ProElement::setOpacity(double v) { EDIT(P(1), m.setReal(5, v)); }
QList<ProPathPoint> ProElement::path() const
{
    QList<ProPathPoint> r;
    for (const auto &p : orEmpty(g().message(8)).messages(2)) {
        const auto a = orEmpty(p.message(1)), b = orEmpty(p.message(2)), c = orEmpty(p.message(3));
        r.append({a.real(1).value_or(0), a.real(2).value_or(0), b.real(1).value_or(0), b.real(2).value_or(0), c.real(1).value_or(0), c.real(2).value_or(0)});
    }
    return r;
}
bool ProElement::fillEnabled() const { return orEmpty(g().message(9)).boolean(4); }
void ProElement::setFillEnabled(bool v) { EDIT(P(1, 9), m.setBool(4, v)); }
std::optional<ProColor> ProElement::fillColor() const { const auto c = g().at({9, 1}); return c ? std::optional(ProColor(*c)) : std::nullopt; }
void ProElement::setFillColor(const std::optional<ProColor> &v) { EDIT(P(1, 9), m.setMessage(1, v ? std::optional(v->raw()) : std::nullopt); if (v) m.remove(3)); }
std::optional<ProMedia> ProElement::fillMedia() const { const auto c = g().at({9, 3}); return c ? std::optional(ProMedia(*c)) : std::nullopt; }
void ProElement::setFillMedia(const std::optional<ProMedia> &v) { EDIT(P(1, 9), m.setMessage(3, v ? std::optional(v->raw) : std::nullopt); if (v) m.remove(1)); }
bool ProElement::strokeEnabled() const { return orEmpty(g().message(10)).boolean(5); }
void ProElement::setStrokeEnabled(bool v) { EDIT(P(1, 10), m.setBool(5, v)); }
double ProElement::strokeWidth() const { return orEmpty(g().message(10)).real(2).value_or(0); }
void ProElement::setStrokeWidth(double v) { EDIT(P(1, 10), m.setReal(2, v)); }
ProColor ProElement::strokeColor() const { const auto c = g().at({10, 3}); return c ? ProColor(*c) : ProColor::white(); }
void ProElement::setStrokeColor(const ProColor &v) { EDIT(P(1, 10), m.setMessage(3, v.raw())); }
bool ProElement::shadowEnabled() const { return orEmpty(g().message(11)).boolean(7); }
void ProElement::setShadowEnabled(bool v) { EDIT(P(1, 11), m.setBool(7, v)); }
ProShadow ProElement::shadow() const { return ProShadow::from(orEmpty(g().message(11))); }
void ProElement::setShadow(const ProShadow &v) { EDIT(P(1, 11), v.write(m)); }

std::optional<QByteArray> ProElement::rtf() const { return orEmpty(g().message(13)).data(5); }
void ProElement::setRtf(const std::optional<QByteArray> &v) { EDIT(P(1, 13), m.setData(5, v)); }
ProElement::VerticalAlignment ProElement::verticalAlignment() const { return choice<VerticalAlignment>(orEmpty(g().message(13)).integer(6), 2); }
void ProElement::setVerticalAlignment(VerticalAlignment v) { EDIT(P(1, 13), m.setInt(6, unlessZero(int(v)))); }
ProElement::Scaling ProElement::textScaling() const { return choice<Scaling>(orEmpty(g().message(13)).integer(7), 4); }
void ProElement::setTextScaling(Scaling v) { EDIT(P(1, 13), m.setInt(7, unlessZero(int(v)))); }
std::optional<double> ProElement::smallestText() const { return orEmpty(g().message(13)).real(50001); }
void ProElement::setSmallestText(std::optional<double> v) { EDIT(P(1, 13), m.setReal(50001, v)); }
ProElement::LineTransform ProElement::lineTransform() const { return choice<LineTransform>(orEmpty(g().message(13)).integer(10), 4); }
void ProElement::setLineTransform(LineTransform v) { EDIT(P(1, 13), m.setInt(10, unlessZero(int(v)))); }
void ProElement::setHidden(bool v) { EDIT(P(1), m.setBool(16, v)); }
void ProElement::setLocked(bool v) { EDIT(P(1), m.setBool(6, v)); }
ProElement::Capitalization ProElement::capitalization() const { return choice<Capitalization>(orEmpty(g().at({13, 3})).integer(2), 4); }
void ProElement::setCapitalization(Capitalization v) { EDIT(P(1, 13, 3), m.setInt(2, unlessZero(int(v)))); }
std::optional<ProElement::Alignment> ProElement::alignment() const { const auto v = orEmpty(g().at({13, 3, 6})).integer(1); return v && *v >= 0 && *v <= 4 ? std::optional(Alignment(*v)) : std::nullopt; }
void ProElement::setAlignment(std::optional<Alignment> v) { EDIT(P(1, 13, 3, 6), m.setInt(1, v ? std::optional<qint64>(int(*v)) : std::nullopt)); }
std::optional<QString> ProElement::fontName() const { return orEmpty(g().at({13, 3, 1})).string(1); }
void ProElement::setFontName(const std::optional<QString> &v) { EDIT(P(1, 13, 3, 1), m.setString(1, v)); }
std::optional<double> ProElement::fontSize() const { return orEmpty(g().at({13, 3, 1})).real(2); }
void ProElement::setFontSize(std::optional<double> v) { EDIT(P(1, 13, 3, 1), m.setReal(2, v)); }
std::optional<ProColor> ProElement::textColor() const { const auto c = g().at({13, 3, 3}); return c ? std::optional(ProColor(*c)) : std::nullopt; }
void ProElement::setTextColor(const std::optional<ProColor> &v) { EDIT(P(1, 13, 3), m.setMessage(3, v ? std::optional(v->raw()) : std::nullopt)); }
bool ProElement::textShadowEnabled() const { return orEmpty(g().at({13, 4})).boolean(7); }
void ProElement::setTextShadowEnabled(bool v) { EDIT(P(1, 13, 4), m.setBool(7, v)); }
ProShadow ProElement::textShadow() const { return ProShadow::from(orEmpty(g().at({13, 4}))); }
void ProElement::setTextShadow(const ProShadow &v) { EDIT(P(1, 13, 4), v.write(m)); }
#undef EDIT
#undef P

// MARK: Theme

std::optional<ProTheme> ProTheme::parse(const QByteArray &data, QString *error)
{
    auto m = WireMessage::parse(data, error);
    if (!m) return std::nullopt;
    ProTheme t;
    t.raw = std::move(*m);
    t.slides = wrapped<Slide>(t.raw.messages(3));
    return t;
}
QByteArray ProTheme::encoded() const { WireMessage m = raw; if (const auto s = raws(slides); m.messages(3) != s) m.setMessages(3, s); return m.encoded(); }

} // namespace amvon
