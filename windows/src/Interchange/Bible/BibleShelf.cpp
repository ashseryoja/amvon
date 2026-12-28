#include "BibleShelf.h"
#include "BibleFiles.h"
#include "Core/Workspace.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTimeZone>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace amvon {

static const qint64 beginning = 978307200; // 1 January 2001, in the seconds other systems count
Moment Moment::now() { return {double(QDateTime::currentMSecsSinceEpoch()) / 1000 - double(beginning)}; }
QDateTime Moment::date() const { return QDateTime::fromMSecsSinceEpoch(qint64((seconds + double(beginning)) * 1000)); }

static QList<BibleBook::Name> namesOf(const Bible &b) { QList<BibleBook::Name> out; for (const auto &x : b.books) out.append({x.name, x.code}); return out; }
LoadedBible::LoadedBible(const BibleInfo &i, const Bible &b) : info(i), bible(b), search(b), finder(b), names(namesOf(b)) {}

BibleShelf::BibleShelf(const QString &root, QObject *parent) : QObject(parent), list(root + u"/Settings/bibles.json"_s, {}), discard([](const QString &f) { QFile::moveToTrash(f); }), folder(root + u"/Bibles"_s) {}

BibleShelf::Packed BibleShelf::pack(const Bible &b)
{
    const QByteArray d = QJsonDocument(json::write(b).toObject()).toJson(QJsonDocument::Compact);
    return {d, QString::fromLatin1(QCryptographicHash::hash(d, QCryptographicHash::Sha256).toHex())};
}
BibleShelf::Added BibleShelf::add(const QString &path, const StopSign &sign)
{
    const Bible b = biblefile::read(path, sign);
    sign.check();
    return add(b, QFileInfo(path).fileName(), QFileInfo(path).completeBaseName());
}
BibleShelf::Added BibleShelf::add(const Bible &b, const QString &source, const QString &name, const std::optional<QString> &site)
{
    const Packed p = pack(b);
    const auto old = work::onMain([&]() -> std::optional<BibleInfo> { for (const auto &i : list.items()) if (i.fingerprint == p.fingerprint && i.site == site) return i; return std::nullopt; });
    if (old) return {*old, false};
    BibleInfo i;
    i.name = !b.name.isEmpty() ? b.name : !name.isEmpty() ? name : source;
    i.abbreviation = b.abbreviation;
    i.language = b.language;
    i.books = int(b.books.size());
    i.verses = b.verseCount();
    i.source = source;
    i.fingerprint = p.fingerprint;
    i.site = site;
    if (site) i.checked = Moment::now();
    QString error;
    if (!files::write(file(i.id), p.data, &error)) throw Failure(Failure::Kind::Disk, error);
    work::onMain([&] { auto all = list.items(); all.append(i); list.set(all); list.save(); });
    return {i, true};
}
void BibleShelf::replace(const QUuid &id, const Bible &b)
{
    const Packed p = pack(b);
    const auto old = work::onMain([&] { return list.find(id) ? std::optional(*list.find(id)) : std::nullopt; });
    if (!old) throw Failure(Failure::Kind::Missing, u"The translation"_s);
    // The old text keeps a name one can recognise in the Recycle Bin.
    const QString now = file(id), away = files::freePath(folder, old->name + u' ' + QDateTime::currentDateTimeUtc().toString(u"yyyy-MM-ddTHHmmssZ"_s), u".json"_s);
    const bool isKept = QFile::copy(now, away);
    QString error;
    if (!files::write(now, p.data, &error)) { if (isKept) QFile::remove(away); throw Failure(Failure::Kind::Disk, error); }
    if (isKept) discard(away);
    { QMutexLocker l(&lock); loaded.remove(id); }
    work::onMain([&] {
        list.editItem(id, [&](BibleInfo &i) { i.books = int(b.books.size()); i.verses = b.verseCount(); i.fingerprint = p.fingerprint; i.checked = Moment::now(); });
        list.save();
    });
}
void BibleShelf::noteChecked(const QUuid &id) { list.editItem(id, [](BibleInfo &i) { i.checked = Moment::now(); }); list.save(); }
BibleText BibleShelf::load(const QUuid &id)
{
    { QMutexLocker l(&lock); if (const auto b = loaded.value(id)) return b; }
    const auto info = work::onMain([&] { return list.find(id) ? std::optional(*list.find(id)) : std::nullopt; });
    const auto data = info ? files::read(file(id)) : std::nullopt;
    if (!data) throw Failure(Failure::Kind::Missing, info ? info->name : u"The translation"_s);
    const auto doc = QJsonDocument::fromJson(*data);
    Bible b;
    if (!doc.isObject() || !json::read(QJsonValue(doc.object()), b)) throw Failure(Failure::Kind::Unreadable, info->name);
    const auto out = std::make_shared<const LoadedBible>(*info, b);
    QMutexLocker l(&lock);
    loaded.insert(id, out);
    return out;
}
void BibleShelf::remove(const QUuid &id)
{
    auto all = list.items();
    all.removeIf([&](const BibleInfo &i) { return i.id == id; });
    list.set(all);
    list.save();
    { QMutexLocker l(&lock); loaded.remove(id); }
    discard(file(id));
}

PresentationDocument *passages::open(const ProPresentation &p, AppContext &context, QString *error)
{
    const QString folder = context.workspace()->root + u"/Passages"_s, path = files::freePath(folder, p.name(), u".pro"_s);
    if (!files::write(path, p.encoded(), error)) return nullptr;
    // Old ones go, except those still on air.
    QStringList used{path};
    for (const auto &s : {context.live()->slide(), context.live()->announcement()}) if (s) used.append(s->document);
    if (auto *d = context.documents()->current()) used.append(d->path());
    auto all = QDir(folder).entryInfoList({u"*.pro"_s}, QDir::Files);
    // The later of both times: Windows gives a new file the birthday of one that had its name a moment ago.
    const auto made = [](const QFileInfo &f) { const auto d = f.birthTime(), l = f.lastModified(); return d.isValid() && d > l ? d : l; };
    std::stable_sort(all.begin(), all.end(), [&](const QFileInfo &a, const QFileInfo &b) { return made(a) > made(b); });
    for (const auto &old : all.mid(keep)) {
        if (std::any_of(used.begin(), used.end(), [&](const QString &u) { return files::same(u, old.filePath()); })) continue;
        context.documents()->close(old.filePath());
        QFile::remove(old.filePath());
    }
    return context.documents()->document(path, error);
}

} // namespace amvon
