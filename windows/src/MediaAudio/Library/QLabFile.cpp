#include "QLabFile.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <cmath>
#include <cstring>

namespace amvon {

// MARK: The property list

std::optional<qint64> BinaryList::number(qint64 from, qint64 n) const
{
    if (n <= 0 || n > 8 || from < 0 || n > bytes.size() || from > bytes.size() - n) return std::nullopt;
    quint64 v = 0;
    for (qint64 i = 0; i < n; ++i) v = v << 8 | at(from + i);
    return qint64(v);
}
std::shared_ptr<BinaryList> BinaryList::open(const QByteArray &d)
{
    if (d.size() <= 40 || !d.startsWith("bplist00")) return nullptr;
    auto l = std::make_shared<BinaryList>();
    l->bytes = d;
    const qint64 end = d.size() - 32, width = l->at(end + 6);
    const auto count = l->number(end + 8, 8), first = l->number(end + 16, 8), table = l->number(end + 24, 8);
    if (!count || !first || !table || *count <= 0 || *count >= d.size() || *table <= 0 || *table >= end) return nullptr;
    l->refSize = l->at(end + 7);
    l->top = *first >= 0 && *first < *count ? int(*first) : -1;
    l->offsets.reserve(*count);
    for (qint64 i = 0; i < *count; ++i) {
        const auto o = l->number(*table + i * width, width);
        if (!o || *o < 0 || *o >= end) return nullptr;
        l->offsets.append(*o);
    }
    return l;
}
std::optional<QList<int>> BinaryList::refs(qint64 from, qint64 n) const
{
    if (n < 0 || refSize <= 0 || n > bytes.size() / refSize) return std::nullopt;
    QList<int> r;
    r.reserve(n);
    for (qint64 i = 0; i < n; ++i) {
        const auto v = number(from + i * refSize, refSize);
        if (!v) return std::nullopt;
        r.append(*v >= 0 && *v < offsets.size() ? int(*v) : -1);
    }
    return r;
}
const BinaryList::Value *BinaryList::object(int ref) const
{
    if (ref < 0 || ref >= offsets.size()) return nullptr;
    auto i = known.constFind(ref);
    if (i == known.constEnd()) { auto v = std::make_shared<std::optional<Value>>(read(ref)); i = known.insert(ref, v); }
    return i->get()->has_value() ? &**i->get() : nullptr;
}
bool BinaryList::isText(int ref) const { if (ref < 0 || ref >= offsets.size()) return false; const int k = at(offsets[ref]) >> 4; return k == 5 || k == 6; }
std::optional<BinaryList::Value> BinaryList::read(int ref) const
{
    qint64 p = offsets[ref];
    const int kind = at(p) >> 4;
    qint64 n = at(p) & 15;
    ++p;
    if (n == 15 && (kind == 4 || kind == 5 || kind == 6 || kind == 10 || kind == 12 || kind == 13)) {
        if (p >= bytes.size()) return std::nullopt;
        const qint64 w = 1LL << (at(p) & 15);
        const auto l = number(p + 1, w);
        if (!l || *l < 0) return std::nullopt;
        n = *l; p += 1 + w;
    }
    const auto holds = [&](qint64 c) { return c >= 0 && c <= bytes.size() - p; };
    switch (kind) {
    case 0: return n == 8 ? Value(0.0) : n == 9 ? Value(1.0) : Value(None{});
    case 1: { const qint64 w = 1LL << n; const auto v = w > 8 ? number(p + w - 8, 8) : number(p, w); if (!v) return std::nullopt; return Value(double(*v)); }
    case 2: case 3: {
        const auto v = number(p, 1LL << n);
        if (!v) return std::nullopt;
        if (n == 2) { const quint32 b = quint32(*v); float f; std::memcpy(&f, &b, 4); return Value(double(f)); }
        double f; const qint64 b = *v; std::memcpy(&f, &b, 8);
        return Value(f);
    }
    case 4: if (!holds(n)) return std::nullopt; return Value(bytes.mid(p, n));
    case 5: if (!holds(n)) return std::nullopt; return Value(QString::fromUtf8(bytes.constData() + p, n));
    case 6: {
        if (n > bytes.size() / 2 || !holds(n * 2)) return std::nullopt;
        QString s(n, Qt::Uninitialized);
        for (qint64 i = 0; i < n; ++i) s[i] = QChar(char16_t(at(p + i * 2) << 8 | at(p + i * 2 + 1)));
        return Value(s);
    }
    case 8: { const auto v = number(p, n + 1); if (!v || *v < 0 || *v > 0x7fffffff) return std::nullopt; return Value(Link{int(*v)}); }
    case 10: case 12: { const auto r = refs(p, n); if (!r) return std::nullopt; return Value(*r); }
    case 13: {
        const auto k = refs(p, n), v = refs(p + n * refSize, n);
        if (!k || !v) return std::nullopt;
        Map m;
        // Only texts are looked up: in a damaged file the keys may be dictionaries that lead back here.
        for (int i = 0; i < k->size(); ++i) if (isText(k->at(i))) if (const auto *x = object(k->at(i))) if (const auto *s = std::get_if<QString>(x)) m.insert(*s, v->at(i));
        return Value(m);
    }
    default: return Value(None{});
    }
}

namespace qlab {
namespace {

// MARK: The archive

struct Archive;
/// One object of a keyed archive. Without an archive: nothing.
struct Archived {
    std::shared_ptr<const Archive> archive;
    int ref = -1;
    const BinaryList::Value *value = nullptr;
    explicit operator bool() const { return value; }
    /// A property of an object.
    Archived operator[](const char *key) const;
    /// A value of an archived dictionary with text keys.
    Archived entry(const QString &key) const;
    /// The members of an archived array, or the values of a dictionary.
    QList<Archived> list() const;
    /// A text may be wrapped in an object. In a damaged file the wrapping may lead back to itself, so it ends after a few steps; the same goes for data.
    std::optional<QString> text(int steps = 3) const;
    std::optional<double> number() const { const auto *n = value ? std::get_if<double>(value) : nullptr; return n && std::isfinite(*n) ? std::optional(*n) : std::nullopt; }
    std::optional<QByteArray> data(int steps = 3) const;
    QString className() const { return (*this)["$class"]["$classname"].text().value_or(QString()); }
private:
    const QList<int> *objects(const char *key) const;
};
struct Archive : std::enable_shared_from_this<Archive> {
    std::shared_ptr<BinaryList> list;
    QList<int> objects;
    Archived follow(int ref) const
    {
        const auto *v = list->object(ref);
        if (!v) return {};
        if (const auto *l = std::get_if<BinaryList::Link>(v)) {
            if (l->to >= objects.size()) return {};
            const auto *o = list->object(objects[l->to]);
            return o ? Archived{shared_from_this(), objects[l->to], o} : Archived{};
        }
        return {shared_from_this(), ref, v};
    }
    static Archived open(const QByteArray &d)
    {
        auto a = std::make_shared<Archive>();
        a->list = BinaryList::open(d);
        if (!a->list) return {};
        const auto map = [&](int ref) { const auto *v = a->list->object(ref); return v ? std::get_if<BinaryList::Map>(v) : nullptr; };
        const auto *top = map(a->list->top);
        if (!top || !top->contains(QStringLiteral("$objects")) || !top->contains(QStringLiteral("$top"))) return {};
        const auto *all = a->list->object(top->value(QStringLiteral("$objects")));
        const auto *objects = all ? std::get_if<QList<int>>(all) : nullptr;
        const auto *start = map(top->value(QStringLiteral("$top")));
        if (!objects || !start || start->isEmpty()) return {};
        a->objects = *objects;
        return a->follow(start->value(QStringLiteral("root"), start->cbegin().value()));
    }
};
Archived Archived::operator[](const char *key) const
{
    const auto *m = value ? std::get_if<BinaryList::Map>(value) : nullptr;
    if (!m) return {};
    const auto i = m->constFind(QLatin1String(key));
    return i == m->constEnd() ? Archived{} : archive->follow(*i);
}
const QList<int> *Archived::objects(const char *key) const
{
    const auto *m = value ? std::get_if<BinaryList::Map>(value) : nullptr;
    if (!m) return nullptr;
    const auto i = m->constFind(QLatin1String(key));
    const auto *a = i == m->constEnd() ? nullptr : archive->list->object(*i);
    return a ? std::get_if<QList<int>>(a) : nullptr;
}
Archived Archived::entry(const QString &key) const
{
    const auto *k = objects("NS.keys"), *o = objects("NS.objects");
    if (k && o) for (int i = 0; i < std::min(k->size(), o->size()); ++i) if (archive->follow(k->at(i)).text() == key) return archive->follow(o->at(i));
    return {};
}
QList<Archived> Archived::list() const
{
    QList<Archived> r;
    if (const auto *o = objects("NS.objects")) for (const int i : *o) if (const auto x = archive->follow(i)) r.append(x);
    return r;
}
std::optional<QString> Archived::text(int steps) const
{
    if (!value) return std::nullopt;
    if (const auto *s = std::get_if<QString>(value)) return *s == u"$null" ? std::nullopt : std::optional(*s);
    if (steps == 0) return std::nullopt;
    if (const auto s = (*this)["NS.string"].text(steps - 1)) return s;
    return (*this)["NSString"].text(steps - 1);
}
std::optional<QByteArray> Archived::data(int steps) const
{
    if (!value) return std::nullopt;
    if (const auto *d = std::get_if<QByteArray>(value)) return *d;
    return steps == 0 ? std::nullopt : (*this)["NS.data"].data(steps - 1);
}

// MARK: Cues to playlists

struct Cue {
    Archived node;
    QString kind, id;
    QDir folder;
    QList<Cue> cues;
    /// A cue lies in one place only. Without this a damaged file, where a group holds itself, would be read for ever.
    static Cue read(const Archived &n, const QDir &f, QSet<int> &seen, int depth)
    {
        Cue c{n, n.className(), n["uniqueID"].text().value_or(QString()), f, {}};
        seen.insert(n.ref);
        if (depth <= 40) for (const auto &x : n["cues"].list()) if (!seen.contains(x.ref)) c.cues.append(read(x, f, seen, depth + 1));
        return c;
    }
    static Cue read(const Archived &n, const QDir &f) { QSet<int> seen; return read(n, f, seen, 0); }
    bool isGroup() const { return kind == u"GroupCue" || kind == u"CueList" || !cues.isEmpty(); }
    bool isSound() const { return kind == u"AudioCue"; }
    QString name() const { return node["name"].text().value_or(QString()); }
    QList<Cue> sounds() const { QList<Cue> r; for (const auto &c : cues) if (c.isSound()) r.append(c); return r; }
    std::optional<double> number(const char *k) const { return node[k].number(); }
    bool isOn(const char *k) const { return number(k) == 1.0; }
    int first(QStringView k) const { for (int i = 0; i < cues.size(); ++i) if (cues[i].kind == k) return i; return -1; }
    /// Something else fades away before the sound starts: this is an interruption.
    bool interrupts() const { const int s = first(u"AudioCue"), f = first(u"FadeCue"); return s >= 0 && f >= 0 && f < s; }
    std::optional<double> fade() const
    {
        const int i = first(u"FadeCue");
        if (i < 0) return std::nullopt;
        auto d = cues[i].number("duration");
        if (!d) d = cues[i].node["fade"]["duration"].number();
        return d ? std::optional(std::clamp(*d, 0.0, 600.0)) : std::nullopt;
    }
    bool holds(const std::optional<QString> &t) const { return t && (id == *t || std::any_of(cues.begin(), cues.end(), [&](const auto &c) { return c.holds(t); })); }
    std::optional<KeyShortcut> shortcut() const
    {
        const auto h = node["hotKey"];
        const auto code = h["QLActionKeyKeyCode"].number();
        if (!isOn("useHotKey") || !code || *code < 0 || *code >= 256) return std::nullopt;
        int f = 0;
        if (h["QLActionKeyCommand"].number() == 1.0) f |= KeyShortcut::Command;
        if (h["QLActionKeyShift"].number() == 1.0) f |= KeyShortcut::Shift;
        if (h["QLActionKeyOption"].number() == 1.0) f |= KeyShortcut::Option;
        if (h["QLActionKeyControl"].number() == 1.0) f |= KeyShortcut::Control;
        const KeyShortcut s(int(*code), f);
        return s.isAllowed() ? std::optional(s) : std::nullopt;
    }
    /// The sound of an audio cue as a track, with its start, end and level.
    std::optional<MediaItem> track() const
    {
        const auto f = node["fileTarget"];
        if (!f) return std::nullopt;
        const auto relative = f["relativePath"].text(), known = f["lastKnownPath"].text();
        const QString beside = relative ? QDir::cleanPath(folder.absoluteFilePath(*relative)) : QString();
        const QString path = !beside.isEmpty() && QFileInfo::exists(beside) ? beside : known ? *known : beside;
        if (path.isEmpty()) return std::nullopt;
        MediaItem i(name().isEmpty() ? QFileInfo(path).completeBaseName() : name(), path, MediaItem::Kind::Audio);
        i.playback = PlaybackMode::Next;
        const double length = number("lastSeenFileDuration").value_or(0);
        if (const auto s = number("startTime"); s && *s > 0.01 && (length <= 0 || *s < length)) i.inPoint = *s;
        if (const auto e = number("endTime"); e && *e > i.inPoint + 0.05 && (length <= 0 || *e < length - 0.05)) i.outPoint = *e;
        for (const auto &l : node["levels"]["entries"].list()) if (l["row"].number() == 0.0 && l["column"].number() == 0.0) { if (const auto v = l["initialLevel"].number()) i.volume = std::clamp(*v, 0.0, 1.0); break; }
        return i;
    }
};
void gather(const Cue &g, QList<Playlist> &out, bool isTop = true)
{
    QList<Cue> groups, parts;
    for (const auto &c : g.cues) if (c.isGroup()) { groups.append(c); if (!c.sounds().isEmpty()) parts.append(c); }
    QList<MediaItem> sounds;
    for (const auto &c : g.sounds()) if (const auto t = c.track()) sounds.append(*t);
    // One group for each interruption, all in a group of their own: that is one playlist with one rule.
    if (!isTop && sounds.isEmpty() && parts.size() > 1 && parts.size() == groups.size() && std::all_of(parts.begin(), parts.end(), [](const auto &p) { return p.interrupts() && p.sounds().size() == 1; })) {
        Playlist p;
        p.name = g.name(); p.shuffles = true;
        p.rules.ending = DJRules::Ending::Back; p.rules.fade = parts.first().fade().value_or(p.rules.fade); p.rules.shortcut = g.shortcut();
        for (const auto &x : parts) if (const auto t = x.sounds().first().track()) p.items.append(*t);
        if (!p.items.isEmpty()) out.append(p);
        return;
    }
    // Sounds that lie loose in a cue list come after its groups.
    if (isTop) for (const auto &x : groups) gather(x, out, false);
    if (!sounds.isEmpty()) {
        const double mode = g.number("groupMode").value_or(0);
        const bool again = g.isOn("playlistLoop") || std::any_of(g.cues.begin(), g.cues.end(), [&](const auto &c) { return c.kind == u"StartCue" && g.holds(c.node["cueTargetUniqueID"].text()); });
        bool runsOn = mode == 6 || again;
        const auto all = g.sounds();
        for (int i = 0; i + 1 < all.size(); ++i) runsOn = runsOn || all[i].number("continueMode").value_or(0) > 0;
        Playlist p;
        p.name = g.name().isEmpty() ? QStringLiteral("QLab") : g.name();
        p.rules.ending = g.interrupts() ? DJRules::Ending::Back : runsOn && !isTop ? DJRules::Ending::Next : DJRules::Ending::Stop;
        if (const auto f = g.fade(); f && g.interrupts()) p.rules.fade = *f;
        p.rules.crossfade = g.isOn("playlistCrossfade") ? std::clamp(g.number("playlistCrossfadeDuration").value_or(3), 0.0, 600.0) : 0;
        if (!isTop) p.rules.shortcut = g.shortcut();
        p.shuffles = g.isOn("playlistShuffle") || mode == 4; p.repeats = again; p.items = sounds;
        out.append(p);
    }
    if (!isTop) for (const auto &x : groups) gather(x, out, false);
}
} // namespace

Result read(const QString &path)
{
    const QString unreadable = QStringLiteral("This is not a QLab workspace Amvon can read.");
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 512LL << 20) return {{}, unreadable};
    const auto outer = Archive::open(f.readAll());
    auto root = outer.entry(QStringLiteral("cueLists"));
    if (!root) root = outer["cueLists"];
    if (!root) return {{}, unreadable};
    // The cues are an archive inside the archive.
    Archived lists = root;
    if (const auto d = root.data()) { lists = Archive::open(*d); if (!lists) return {{}, unreadable}; }
    const QDir folder = QFileInfo(path).absoluteDir();
    // QLab keeps its cue lists in one more group, without a name.
    const auto whole = Cue::read(lists, folder);
    const bool isWrapped = whole.name().isEmpty() && !whole.cues.isEmpty() && std::all_of(whole.cues.begin(), whole.cues.end(), [](const auto &c) { return c.isGroup(); });
    QList<Archived> top;
    if (!lists["cues"]) top = lists.list(); else if (isWrapped) for (const auto &c : whole.cues) top.append(c.node); else top.append(lists);
    Result r;
    for (const auto &l : top) gather(Cue::read(l, folder), r.playlists);
    if (r.playlists.isEmpty()) r.error = QStringLiteral("This QLab workspace has no audio cues in it.");
    return r;
}

} // namespace qlab
} // namespace amvon
