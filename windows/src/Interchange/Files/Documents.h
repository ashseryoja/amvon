#pragma once
#include "Interchange/DeckBuilder.h"
#include "Interchange/Work.h"
#include "Interchange/Zip.h"
#include <QFileInfo>
#include <QImage>
#include <QStringList>

namespace amvon {

/// Text of documents, reduced to paragraphs. Formatting is dropped on purpose: songs get their look from the theme.
namespace textimport {
const QStringList &extensions();
QString text(const QString &path);
/// Paragraphs become lines; empty paragraphs and page breaks become blank lines, which divide slides.
QString docx(const ZipReader &zip, const QString &name);
}

/// The pages of a PDF, drawn by the system. Each stays in the thread that opened it.
class PdfPages {
public:
    virtual ~PdfPages() = default;
    virtual int count() const = 0;
    /// A page on white, `longest` pixels at its longer side but at most eight for a point. Null if it cannot be drawn.
    virtual QImage page(int i, double longest) = 0;
    /// Throws when the file is damaged or has a password.
    static std::unique_ptr<PdfPages> open(const QString &path);
};

/// Pages of a PDF and picture files as slides. Pictures are written into the media folder of the workspace.
namespace pictureimport {
const QStringList &extensions();
inline constexpr int maximumPages = 1000;
ProPresentation pdf(const QString &path, const DeckBuilder &builder, const QString &mediaFolder, const StopSign &sign = {}, const ProgressReport &progress = {});
struct Pictures { ProPresentation presentation; QStringList skipped; };
/// One slide per picture, in the order given. Slides link to the pictures where they are, unless `copies` is on.
Pictures pictures(const QStringList &paths, const QString &title, const DeckBuilder &builder, bool fills, const QString &mediaFolder, bool copies = false, const StopSign &sign = {}, const ProgressReport &progress = {});
}

/// Files are collected in a hidden folder and appear under their final name only when all of them are ready.
class Staged {
    Q_DISABLE_COPY_MOVE(Staged)
public:
    Staged(const QString &parent, const QString &name);
    /// Whatever is not finished disappears again.
    ~Staged();
    const QString folder, target;
    /// Moves the folder to its place; an empty one is taken away.
    void finish();
private:
    bool done = false;
};
void writeFile(const QString &path, const QByteArray &data);
/// Every file in a folder and the folders inside it. Hidden ones are left out, with everything a hidden folder holds.
void filesBelow(const QString &folder, const std::function<bool(const QFileInfo &)> &goOn);

} // namespace amvon
