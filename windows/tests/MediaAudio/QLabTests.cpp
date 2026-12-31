#include "Bench.h"
#include "MediaAudio/Interface/Desk.h"
#include "MediaAudio/Library/QLabFile.h"
#include <QRandomGenerator>
#include <QtEndian>
#include <cstring>

using namespace amvon;
using namespace amvon::tests;

namespace {
/// Workspaces in the shape QLab stores them, made here from nothing: a keyed archive in a binary property list, with one more inside.
struct Node;
using Part = std::shared_ptr<Node>;
using Parts = QList<std::pair<QString, Part>>;
struct Node {
    enum Kind { Whole, Real, Yes, No, Text, Data, List, Map, Link, Object, Dictionary, Set } kind = Whole;
    qint64 number = 0;
    double real = 0;
    QString text;
    QByteArray data;
    QList<Part> list;
    Parts map;
};
Part node(Node::Kind k) { auto n = std::make_shared<Node>(); n->kind = k; return n; }
Part whole(qint64 v) { auto n = node(Node::Whole); n->number = v; return n; }
Part real(double v) { auto n = node(Node::Real); n->real = v; return n; }
Part flag(bool v) { return node(v ? Node::Yes : Node::No); }
Part words(const QString &v) { auto n = node(Node::Text); n->text = v; return n; }
Part data(const QByteArray &v) { auto n = node(Node::Data); n->data = v; return n; }
Part link(int to) { auto n = node(Node::Link); n->number = to; return n; }
Part list(const QList<Part> &v) { auto n = node(Node::List); n->list = v; return n; }
Part map(const Parts &v) { auto n = node(Node::Map); n->map = v; return n; }
/// An object of a class; the values that are objects themselves become links.
Part object(const QString &type, const Parts &v) { auto n = node(Node::Object); n->text = type; n->map = v; return n; }
Part dictionary(const Parts &v) { auto n = node(Node::Dictionary); n->map = v; return n; }
Part array(const QList<Part> &v) { auto n = node(Node::Set); n->list = v; return n; }

QByteArray big(quint64 v, int bytes) { QByteArray r; for (int i = bytes - 1; i >= 0; --i) r.append(char(v >> (8 * i) & 255)); return r; }
/// The property list itself.
QByteArray write(const Part &top)
{
    QList<Part> all;
    QHash<const Node *, int> place;
    const std::function<void(const Part &)> take = [&](const Part &p) {
        if (place.contains(p.get())) return;
        place.insert(p.get(), int(all.size()));
        all.append(p);
        for (const auto &x : p->list) take(x);
        for (const auto &x : p->map) take(x.second);
    };
    take(top);
    // Keys are objects of their own, after everything else.
    QHash<QString, int> keys;
    QStringList names;
    for (const auto &p : std::as_const(all)) for (const auto &x : p->map) if (!keys.contains(x.first)) { keys.insert(x.first, int(all.size() + names.size())); names.append(x.first); }
    const auto head = [](int kind, qsizetype n) { return n < 15 ? QByteArray(1, char(kind << 4 | n)) : QByteArray(1, char(kind << 4 | 15)) + char(0x12) + big(quint64(n), 4); };
    const auto words = [&](const QString &s) { QByteArray r; const bool plain = std::all_of(s.begin(), s.end(), [](QChar c) { return c.unicode() < 128; }); r = head(plain ? 5 : 6, s.size()); if (plain) return r + s.toLatin1(); for (const auto c : s) r += big(c.unicode(), 2); return r; };
    QByteArray out("bplist00");
    QList<qint64> offsets;
    for (const auto &p : std::as_const(all)) {
        offsets.append(out.size());
        switch (p->kind) {
        case Node::Whole: out += char(0x13); out += big(quint64(p->number), 8); break;
        case Node::Real: { quint64 b; std::memcpy(&b, &p->real, 8); out += char(0x23); out += big(b, 8); break; }
        case Node::Yes: out += char(0x09); break;
        case Node::No: out += char(0x08); break;
        case Node::Text: out += words(p->text); break;
        case Node::Data: out += head(4, p->data.size()) + p->data; break;
        case Node::Link: out += '\x83'; out += big(quint64(p->number), 4); break;
        case Node::List: out += head(10, p->list.size()); for (const auto &x : p->list) out += big(quint64(place[x.get()]), 4); break;
        default: out += head(13, p->map.size()); for (const auto &x : p->map) out += big(quint64(keys[x.first]), 4); for (const auto &x : p->map) out += big(quint64(place[x.second.get()]), 4);
        }
    }
    for (const auto &n : std::as_const(names)) { offsets.append(out.size()); out += words(n); }
    const auto table = out.size();
    for (const auto o : std::as_const(offsets)) out += big(quint64(o), 4);
    return out + QByteArray(6, 0) + char(4) + char(4) + big(quint64(offsets.size()), 8) + big(0, 8) + big(quint64(table), 8);
}
/// The archive in it: every object once in a row, tied together with links.
QByteArray archive(const Part &root)
{
    QList<Part> objects{words(QStringLiteral("$null"))};
    QHash<const Node *, int> known;
    QHash<QString, int> types;
    const auto type = [&](const QString &name) {
        if (!types.contains(name)) { types.insert(name, int(objects.size())); objects.append(map({{QStringLiteral("$classname"), words(name)}, {QStringLiteral("$classes"), list({words(name), words(QStringLiteral("NSObject"))})}})); }
        return link(types[name]);
    };
    const std::function<Part(const Part &)> take = [&](const Part &p) -> Part {
        if (known.contains(p.get())) return link(known[p.get()]);
        const int at = int(objects.size());
        known.insert(p.get(), at);
        objects.append(p);
        if (p->kind == Node::Object) {
            Parts m;
            for (const auto &x : p->map) { const bool isValue = x.second->kind <= Node::No; m.append({x.first, isValue ? x.second : take(x.second)}); }
            m.append({QStringLiteral("$class"), type(p->text)});
            objects[at] = map(m);
        } else if (p->kind == Node::Dictionary) {
            QList<Part> k, v;
            for (const auto &x : p->map) { k.append(take(words(x.first))); v.append(take(x.second)); }
            objects[at] = map({{QStringLiteral("NS.keys"), list(k)}, {QStringLiteral("NS.objects"), list(v)}, {QStringLiteral("$class"), type(QStringLiteral("NSDictionary"))}});
        } else if (p->kind == Node::Set) {
            QList<Part> v;
            for (const auto &x : p->list) v.append(take(x));
            objects[at] = map({{QStringLiteral("NS.objects"), list(v)}, {QStringLiteral("$class"), type(QStringLiteral("NSArray"))}});
        }
        return link(at);
    };
    // Texts made on the way have to stay until the end, or a new one may get the place of an old one.
    const auto start = take(root);
    return write(map({{QStringLiteral("$version"), whole(100000)}, {QStringLiteral("$archiver"), words(QStringLiteral("NSKeyedArchiver"))}, {QStringLiteral("$top"), map({{QStringLiteral("root"), start}})}, {QStringLiteral("$objects"), list(objects)}}));
}

Part unique() { return words(QUuid::createUuid().toString(QUuid::WithoutBraces)); }
Parts with(Parts a, const Parts &b) { for (const auto &x : b) { a.removeIf([&](const auto &y) { return y.first == x.first; }); a.append(x); } return a; }
Part cue(const char *type, const Parts &v) { return object(QString::fromLatin1(type), with({{QStringLiteral("uniqueID"), unique()}}, v)); }
Part track(const QString &file, const QString &name = {}, const Parts &extra = {})
{
    const auto knob = [](int column, double level) { return object(QStringLiteral("AudioLevelKnobs"), {{QStringLiteral("row"), whole(0)}, {QStringLiteral("column"), whole(column)}, {QStringLiteral("initialLevel"), real(level)}}); };
    return cue("AudioCue", with({{QStringLiteral("name"), words(name)}, {QStringLiteral("startTime"), real(0)}, {QStringLiteral("endTime"), real(30)}, {QStringLiteral("lastSeenFileDuration"), real(30)},
        {QStringLiteral("fileTarget"), object(QStringLiteral("F53Alias"), {{QStringLiteral("relativePath"), words(QStringLiteral("audio/") + file)}, {QStringLiteral("lastKnownPath"), words(QStringLiteral("/nowhere/audio/") + file)}})},
        {QStringLiteral("levels"), object(QStringLiteral("AudioLevelMatrix"), {{QStringLiteral("entries"), dictionary({{QStringLiteral("0"), knob(0, 0.5)}, {QStringLiteral("9"), knob(1, 1)}})}})}}, extra));
}
Part fade() { return cue("FadeCue", {{QStringLiteral("duration"), real(1.5)}}); }
Part begin(const QString &id) { return cue("StartCue", {{QStringLiteral("cueTargetUniqueID"), words(id)}}); }
Part group(const QString &name, const QList<Part> &cues, const Parts &extra = {}) { return cue("GroupCue", with({{QStringLiteral("name"), words(name)}, {QStringLiteral("cues"), array(cues)}, {QStringLiteral("groupMode"), whole(6)}}, extra)); }
Parts mode(int m) { return {{QStringLiteral("groupMode"), whole(m)}}; }
QByteArray workspace(const Part &cues) { return archive(dictionary({{QStringLiteral("workspaceName"), words(QStringLiteral("show"))}, {QStringLiteral("cueLists"), data(archive(cues))}})); }
QByteArray workspace(const QList<Part> &cues) { return workspace(group({}, {group(QStringLiteral("Main list"), cues, mode(0))}, mode(0))); }
void put(const QString &path, const QByteArray &d) { QDir().mkpath(QFileInfo(path).path()); QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(d); }
template<class T, class F> auto each(const QList<T> &l, F f) { QList<std::decay_t<decltype(f(l.first()))>> r; for (const auto &x : l) r.append(f(x)); return r; }
}

/// Music brought over from QLab on a Mac.
class QLabTests : public QObject {
    Q_OBJECT
private slots:
    void groupsBecomePlaylists()
    {
        QTemporaryDir f;
        const auto file = [&](const QString &n) { return files::standard(f.filePath(n)); };
        QDir(f.path()).mkpath(QStringLiteral("audio"));
        for (const auto *n : {"a", "b", "c", "d"}) make::tone(file(QStringLiteral("audio/%1.wav").arg(QLatin1String(n))), 0.2);
        const auto first = track("a.wav", {}, {{"uniqueID", words("FIRST")}});
        const auto key = object("F53HotKey", {{"QLActionKeyKeyCode", whole(18)}, {"QLActionKeyCommand", flag(true)}, {"QLActionKeyShift", flag(false)}});
        QList<Part> entrances;
        for (const auto *n : {"a", "b", "c"}) entrances.append(group(QStringLiteral("in ") + QLatin1String(n), {fade(), track(QLatin1String(n) + QStringLiteral(".wav")), fade()}, mode(1)));
        put(file("show.qlab5"), workspace({
            group("Background", {first, track("b.wav", "Bright", {{"startTime", real(2)}, {"endTime", real(9)}}), begin("FIRST")}),
            group("Entrances", entrances, with(mode(1), {{"useHotKey", flag(true)}, {"hotKey", key}})),
            group("Song", {fade(), track("d.wav"), begin("FIRST")}, mode(1)),
            group("Breaks", {track("c.wav"), track("gone.wav")}, {{"playlistShuffle", flag(true)}, {"playlistCrossfade", flag(true)}, {"playlistCrossfadeDuration", real(4)}}),
            group("Lights", {cue("LightCue", {})}),
            track("d.wav"),
        }));
        const auto r = qlab::read(file("show.qlab5"));
        QCOMPARE(r.error, QString());
        const auto &p = r.playlists;
        QCOMPARE(each(p, [](const auto &x) { return x.name; }), QStringList({"Background", "Entrances", "Song", "Breaks", "Main list"}));
        using E = DJRules::Ending;
        QCOMPARE(each(p, [](const auto &x) { return int(x.rules.ending); }), QList<int>({int(E::Next), int(E::Back), int(E::Back), int(E::Next), int(E::Stop)}));
        QCOMPARE(each(p, [](const auto &x) { return int(x.items.size()); }), QList<int>({2, 3, 1, 2, 1}));
        QVERIFY2(p[0].repeats && !p[0].shuffles && p[0].rules.crossfade == 0, "a start cue at the end means over again");
        QCOMPARE(each(p[0].items, [](const auto &i) { return i.name; }), QStringList({"a", "Bright"}));
        QCOMPARE(p[0].items[1].inPoint, 2.0); QCOMPARE(p[0].items[1].outPoint, std::optional(9.0)); QVERIFY(!p[0].items[0].outPoint); QCOMPARE(p[0].items[0].volume, 0.5);
        QCOMPARE(p[0].items[0].path, file("audio/a.wav")); // the file beside the workspace, not the old place
        QVERIFY(p[1].shuffles && p[1].rules.fade == 1.5);
        QVERIFY(p[1].rules.shortcut == KeyShortcut(18, KeyShortcut::Command));
        QVERIFY(p[3].shuffles && !p[3].repeats && p[3].rules.crossfade == 4);
        QCOMPARE(p[3].items[1].path, "/nowhere/audio/gone.wav"); // a lost file keeps its place, to be found again
    }
    void importAddsThem()
    {
        Bench b;
        mediaui::MediaDesk desk(b.engine.get());
        const QString file = b.file("show.qlab5");
        put(file, workspace({group("Back", {track("a.wav"), track("b.wav")}), group("In", {fade(), track("c.wav"), fade()})}));
        desktop::answer = [&](const desktop::Choice &) { return QStringList{file}; };
        desk.dj.pickQLab();
        QVERIFY(soon([&] { return b.library.djPlaylists().size() == 2; }));
        QCOMPARE(each(b.library.djPlaylists(), [](const auto &p) { return p.name; }), QStringList({"Back", "In"}));
        const auto keys = each(b.library.djPlaylists(), [](const auto &p) { return p.dj->shortcut.has_value(); });
        QCOMPARE(keys, QList<bool>({true, true}));
        QVERIFY(!(b.library.djPlaylists()[0].dj->shortcut == b.library.djPlaylists()[1].dj->shortcut));
        QCOMPARE(desk.engine->notice()->text, "Added 2 playlists with 3 tracks from QLab.");
        QCOMPARE(desk.engine->notice()->isError, false);
    }
    /// Two dictionaries, each the key of the other: read as empty and not round and round.
    void keysThatLeadInACircle()
    {
        const QByteArray circle = QByteArray("bplist00") + QByteArray::fromHex("d10101d10000080b") + QByteArray::fromHex("0000000000000101") + big(2, 8) + big(0, 8) + big(14, 8);
        const auto l = BinaryList::open(circle);
        QVERIFY(l);
        for (int i = 0; i < 2; ++i) { const auto *v = l->object(i); QVERIFY(v); const auto *m = std::get_if<BinaryList::Map>(v); QVERIFY(m && m->isEmpty()); }
    }
    void brokenFilesAreRefused()
    {
        QTemporaryDir f;
        const QString path = f.filePath("bad.qlab5");
        const QByteArray good = workspace(QList<Part>{track("a.wav")});
        const auto tried = [&](const QByteArray &d) { put(path, d); return qlab::read(path); };
        QCOMPARE(tried(good).playlists.size(), 1);
        const QString unreadable = "This is not a QLab workspace Amvon can read.";
        for (const auto &d : {QByteArray(), QByteArray("hello"), QByteArray("bplist00") + QByteArray(60, 0), good.left(good.size() / 2), archive(dictionary({{"other", whole(1)}}))}) QCOMPARE(tried(d).error, unreadable);
        // Damage anywhere must end in an error or in fewer cues, never in a crash.
        QRandomGenerator r(7);
        for (int n = 0; n < 400; ++n) { QByteArray d = good; for (int k = 0; k < 4; ++k) d[r.bounded(int(d.size()))] = char(r.bounded(256)); tried(d); }
        QCOMPARE(tried(workspace(group("Empty", {}))).error, "This QLab workspace has no audio cues in it.");
    }
};
AMVON_TEST(QLabTests)
#include "QLabTests.moc"
