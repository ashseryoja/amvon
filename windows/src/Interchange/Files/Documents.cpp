#include "Documents.h"
#include "Core/Workspace.h"
#include "Interchange/Media/MediaLink.h"
#include "Interchange/Report.h"
#include "Interchange/Xml.h"
#include <QBuffer>
#include <QDir>
#include <QDirListing>
#include <QFile>
#include <QFileInfo>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace amvon {

void filesBelow(const QString &folder, const std::function<bool(const QFileInfo &)> &goOn)
{
    using F = QDirListing::IteratorFlag;
    // A point in front hides a file on the Mac only, but means the same in a folder copied from there.
    for (const auto &f : QDirListing(folder, F::Recursive | F::FilesOnly)) if (!(u'/' + f.filePath().mid(folder.size())).contains(u"/.") && !goOn(f.fileInfo())) return;
}
void writeFile(const QString &path, const QByteArray &data) { QString error; if (!files::write(path, data, &error)) throw Failure(Failure::Kind::Disk, error); }

// MARK: Text

const QStringList &textimport::extensions() { static const QStringList l{u"txt"_s, u"text"_s, u"md"_s, u"rtf"_s, u"rtfd"_s, u"docx"_s, u"doc"_s}; return l; }

static QByteArray whole(const QString &path, const QString &name)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) throw Failure(f.exists() ? Failure::Kind::Disk : Failure::Kind::Missing, f.exists() ? f.errorString() : name);
    return f.readAll();
}
static QString ofRtf(const QByteArray &d, const QString &name)
{
    if (!d.trimmed().startsWith("{\\rtf")) throw Failure(Failure::Kind::Unreadable, name);
    return RichText::parse(d).text;
}
QString textimport::text(const QString &path)
{
    const QFileInfo i(path);
    const QString name = i.fileName(), e = i.suffix().toLower();
    if (!i.isDir() && i.size() >= qint64(200) << 20) throw Failure(Failure::Kind::TooLarge, name);
    QString s;
    if (e == u"docx") s = docx(ZipReader(path), name);
    else if (e == u"doc") throw Failure(Failure::Kind::OldOffice, name);
    else if (e == u"rtf") s = ofRtf(whole(path, name), name);
    else if (e == u"rtfd") s = ofRtf(whole(path + u"/TXT.rtf"_s, name), name).remove(QChar(0xFFFC)); // a folder of the Mac with the text and its pictures
    else { const auto t = decodeText(whole(path, name)); if (!t) throw Failure(Failure::Kind::Unreadable, name); s = *t; }
    if (s.trimmed().isEmpty()) throw Failure(Failure::Kind::Empty, name);
    return s;
}
namespace {
struct Word {
    QString out;
    void runs(const XmlNode &n)
    {
        for (const auto &p : n.children) {
            const auto &c = *p;
            if (c.name == u"t") out += c.text;
            else if (c.name == u"tab") out += u'\t';
            else if (c.name == u"br") out += c.attribute(u"type"_s) == u"page" ? u"\n\n"_s : u"\n"_s;
            else if (c.name == u"cr") out += u'\n';
            else if (c.name == u"noBreakHyphen") out += u'-';
            else if (c.name == u"p") block(c);
            else if (c.name == u"pPr" || c.name == u"rPr" || c.name == u"del" || c.name == u"instrText" || c.name == u"footnoteReference" || c.name == u"Fallback" || c.name == u"delText") continue;
            else runs(c);
        }
    }
    void all(const XmlNode *n) { if (n) for (const auto &c : n->children) block(*c); }
    void block(const XmlNode &n)
    {
        if (n.name == u"p") {
            if (n.at({u"pPr", u"pageBreakBefore"})) out += u'\n';
            runs(n);
            out += u'\n';
        } else if (n.name == u"tbl") { for (const auto *row : n.all(u"tr")) for (const auto *cell : row->all(u"tc")) all(cell); }
        else if (n.name == u"sdt") all(n.first(u"sdtContent"));
        else if (n.name != u"tcPr" && n.name != u"tblPr" && n.name != u"sectPr") all(&n);
    }
};
}
QString textimport::docx(const ZipReader &zip, const QString &name)
{
    zip.checkPaths();
    if (!zip.entry(u"word/document.xml"_s)) throw Failure(Failure::Kind::Unreadable, name);
    const auto root = XmlNode::parse(zip.data(u"word/document.xml"_s));
    const auto *body = root->first(u"body");
    if (!body) throw Failure(Failure::Kind::Unreadable, name);
    Word w;
    w.all(body);
    return w.out;
}

// MARK: Pictures

const QStringList &pictureimport::extensions() { static const QStringList l{u"jpg"_s, u"jpeg"_s, u"png"_s, u"heic"_s, u"heif"_s, u"tif"_s, u"tiff"_s, u"gif"_s, u"bmp"_s, u"webp"_s}; return l; }

ProPresentation pictureimport::pdf(const QString &path, const DeckBuilder &builder, const QString &mediaFolder, const StopSign &sign, const ProgressReport &progress)
{
    const QFileInfo i(path);
    const QString name = i.fileName(), title = i.completeBaseName(), base = files::safeName(title);
    const auto doc = PdfPages::open(path);
    const int pages = doc->count();
    if (pages <= 0) throw Failure(Failure::Kind::Empty, name);
    if (pages > maximumPages) throw Failure(Failure::Kind::TooLarge, name);
    Staged staged(mediaFolder, base);
    QList<ProCue> cues;
    for (int n = 0; n < pages; ++n) {
        sign.check();
        tell(progress, u"Drawing pages"_s, n, pages);
        const QImage page = doc->page(n, 3840);
        if (page.isNull()) throw Failure(Failure::Kind::Unreadable, name);
        QByteArray png;
        QBuffer b(&png);
        b.open(QIODevice::WriteOnly);
        if (!page.save(&b, "PNG", 70)) throw Failure(Failure::Kind::Unreadable, name);
        const QString file = base + u" %1.png"_s.arg(n + 1, 3, 10, QLatin1Char('0'));
        writeFile(staged.folder + u'/' + file, png);
        cues.append(builder.cue(QList<ProElement>{builder.picture(QUrl::fromLocalFile(staged.target + u'/' + file), ProSize{double(page.width()), double(page.height())}, u"Page"_s)}, ProColor::black(), QString(), false));
    }
    staged.finish();
    return builder.presentation(title, QList<DeckBuilder::Section>{{u"Pages"_s, cues}});
}
pictureimport::Pictures pictureimport::pictures(const QStringList &paths, const QString &title, const DeckBuilder &builder, bool fills, const QString &mediaFolder, bool copies, const StopSign &sign, const ProgressReport &progress)
{
    Pictures out;
    auto deck = [&](const std::function<QString(const QString &)> &home) {
        QList<ProCue> cues;
        for (qsizetype i = 0; i < paths.size(); ++i) {
            sign.check();
            tell(progress, copies ? u"Copying pictures"_s : u"Reading pictures"_s, i, paths.size());
            const QFileInfo f(paths[i]);
            const auto size = mediafacts::pictureSize(paths[i]);
            if (!size) { out.skipped.append(f.fileName()); continue; }
            cues.append(builder.cue(QList<ProElement>{builder.picture(QUrl::fromLocalFile(home(paths[i])), *size, u"Picture"_s, fills)}, ProColor::black(), f.completeBaseName(), false));
        }
        if (cues.isEmpty()) throw Failure(Failure::Kind::Unreadable, paths.isEmpty() ? title : QFileInfo(paths.first()).fileName());
        out.presentation = builder.presentation(title, QList<DeckBuilder::Section>{{u"Pictures"_s, cues}});
    };
    if (!copies) {
        deck([&](const QString &p) {
            if (!Workspace::isPassing(p)) return files::standard(p);
            QString error;
            const auto to = Workspace::copy(p, mediaFolder, &error);
            if (!to) throw Failure(Failure::Kind::Disk, error);
            return *to;
        });
        return out;
    }
    Staged staged(mediaFolder, files::safeName(title));
    deck([&](const QString &p) {
        const QFileInfo f(p);
        const QString to = files::freePath(staged.folder, f.completeBaseName(), f.suffix().isEmpty() ? QString() : u'.' + f.suffix());
        QFile from(p);
        if (!from.copy(to)) throw Failure(Failure::Kind::Disk, from.errorString());
        return QString(staged.target + u'/' + QFileInfo(to).fileName());
    });
    staged.finish();
    return out;
}

// MARK: Collecting

Staged::Staged(const QString &parent, const QString &name) : folder(parent + u"/.amvon-"_s + text(QUuid::createUuid())), target(files::freePath(parent, name, QString()))
{
    if (!QDir().mkpath(folder)) throw Failure(Failure::Kind::Disk, u"The folder “"_s + QFileInfo(parent).fileName() + u"” could not be made."_s);
}
Staged::~Staged() { if (!done) QDir(folder).removeRecursively(); }
void Staged::finish()
{
    if (QDir(folder).isEmpty()) { QDir().rmdir(folder); done = true; return; }
    if (safecopy::move(folder, target)) { done = true; return; }
    throw Failure(Failure::Kind::Disk, u"“"_s + QFileInfo(target).fileName() + u"” could not be written."_s);
}

} // namespace amvon
