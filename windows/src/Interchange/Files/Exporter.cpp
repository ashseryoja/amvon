#include "Exporter.h"
#include "Core/Workspace.h"
#include "Documents.h"
#include "Interchange/DeckBuilder.h"
#include "Interchange/Media/MediaLink.h"
#include "Render/SlideRenderer.h"
#include <QBuffer>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>
#include <cmath>

using namespace Qt::StringLiterals;

namespace amvon {

using Format = ExportOptions::Format;
QString title(Format f)
{
    switch (f) {
    case Format::Pro: return u"Presentation"_s;
    case Format::Bundle: return u"Bundle"_s;
    case Format::Text: return u"Text"_s;
    case Format::Pdf: return u"PDF"_s;
    case Format::Png: return u"Pictures"_s;
    }
    return {};
}
QString help(Format f)
{
    switch (f) {
    case Format::Pro: return u"The .pro file as it is. Pictures and videos stay where they are."_s;
    case Format::Bundle: return u"One file with the presentations and all pictures, videos and sounds they use, for another computer with Amvon."_s;
    case Format::Text: return u"The words, with the names of the groups."_s;
    case Format::Pdf: return u"Every slide as a page, or several on one sheet."_s;
    case Format::Png: return u"Every slide as a PNG picture, in a folder."_s;
    }
    return {};
}
QString symbol(Format f)
{
    switch (f) {
    case Format::Pro: return u"doc"_s;
    case Format::Bundle: return u"shippingbox"_s;
    case Format::Text: return u"text.alignleft"_s;
    case Format::Pdf: return u"doc.richtext"_s;
    case Format::Png: return u"photo.on.rectangle"_s;
    }
    return {};
}

QList<ExportSlide> exporter::slides(const ProPresentation &p, const std::optional<ProSlide> &theme, const std::optional<ProSlide> &verses, const QString &mediaFolder, bool skipsDisabled)
{
    QList<ExportSlide> out;
    QString media;
    bool isVideo = false;
    for (const auto &[g, c] : p.sequence()) {
        if (skipsDisabled && !c.isEnabled()) continue;
        for (const auto &a : c.actions()) {
            if (!a.isEnabled()) continue;
            if (a.is(ProAction::Clear)) if (const auto m = a.raw.message(26); m && m->integer(4) != 1) if (const auto what = m->integer(2).value_or(0); what == 0 || what == 2) media.clear();
            const auto m = a.media();
            if (!m || (m->content() != ProMedia::Content::Image && m->content() != ProMedia::Content::Video)) continue;
            const auto r = m->raw.message(2) ? medialink::reference(*m->raw.message(2)) : std::nullopt;
            media = r ? medialink::resolve(QUrl::fromLocalFile(medialink::here(*r)), mediaFolder) : QString();
            isVideo = m->content() == ProMedia::Content::Video;
        }
        if (const auto s = c.slide()) out.append({g.name(), c.name(), !p.isScripture(c) ? theming::apply(theme, *s) : verses ? theming::scripture(*verses, *s) : theming::fit(theme, *s), media, isVideo});
    }
    return out;
}
QString exporter::text(const ProPresentation &p, bool groupNames, bool skipsDisabled)
{
    QString out;
    std::optional<QString> last;
    for (const auto &[g, c] : p.sequence()) {
        if (skipsDisabled && !c.isEnabled()) continue;
        QStringList words;
        if (const auto s = c.slide()) for (const auto &e : s->elements()) if (e.rtf() && !e.isHidden()) if (const QString t = plain::text(e); !t.isEmpty()) words.append(t);
        if (groupNames && last != g.id() && !g.name().isEmpty()) out += u'[' + g.name() + u"]\n"_s;
        last = g.id();
        if (!words.isEmpty()) out += words.join(u'\n') + u"\n\n"_s;
    }
    while (out.startsWith(u'\n')) out.remove(0, 1);
    while (out.endsWith(u'\n')) out.chop(1);
    return out + u'\n';
}

static QImage drawn(const ExportSlide &s, int width, const ExportOptions &o, const QString &mediaFolder)
{
    const auto z = s.slide.size();
    const QSize size(width, qBound(1, qRound(width * z.height / qMax(z.width, 1.0)), 32000));
    const bool clear = o.transparent && o.format == Format::Png;
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    if (out.isNull()) throw Failure(Failure::Kind::Disk, u"There is not enough memory for pictures of this size."_s);
    out.fill(clear ? Qt::transparent : Qt::black);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    auto &cache = ImageCache::shared();
    if (o.includesMedia && !clear && !s.media.isEmpty()) {
        const QImage i = s.isVideo ? (cache.videoFrame ? cache.videoFrame(s.media) : QImage()) : cache.image(s.media);
        if (!i.isNull()) {
            const double k = qMax(double(size.width()) / i.width(), double(size.height()) / i.height()), w = i.width() * k, h = i.height() * k;
            p.drawImage(QRectF((size.width() - w) / 2, (size.height() - h) / 2, w, h), cache.reduced(i, k));
        }
    }
    SlideRenderer r;
    r.image = [&](const ProMedia &m) {
        const auto f = m.raw.message(2) ? medialink::reference(*m.raw.message(2)) : std::nullopt;
        const QString path = f ? medialink::resolve(QUrl::fromLocalFile(medialink::here(*f)), mediaFolder) : QString();
        return path.isEmpty() ? QImage() : cache.image(path);
    };
    r.drawsBackground = !clear;
    p.drawImage(0, 0, r.draw(s.slide, size));
    p.end();
    return out;
}
QString exporter::pictures(const QList<ExportSlide> &slides, const QString &name, const QString &parent, const ExportOptions &o, const QString &mediaFolder, const StopSign &sign, const ProgressReport &progress)
{
    if (slides.isEmpty()) throw Failure(Failure::Kind::Empty, name);
    Staged staged(parent, files::safeName(name));
    for (qsizetype i = 0; i < slides.size(); ++i) {
        sign.check();
        tell(progress, u"Drawing slides"_s, i, slides.size());
        QByteArray png;
        QBuffer b(&png);
        b.open(QIODevice::WriteOnly);
        if (!drawn(slides[i], o.width, o, mediaFolder).save(&b, "PNG", 70)) throw Failure(Failure::Kind::Disk);
        const auto &group = slides[i].group;
        writeFile(staged.folder + u'/' + files::safeName(u"%1"_s.arg(i + 1, 3, 10, QLatin1Char('0')) + (group.isEmpty() ? QString() : u' ' + group)) + u".png"_s, png);
    }
    staged.finish();
    return staged.target;
}
void exporter::pdf(const QList<ExportSlide> &slides, const QString &title, const QString &path, const ExportOptions &o, const QString &mediaFolder, const StopSign &sign, const ProgressReport &progress)
{
    if (slides.isEmpty()) throw Failure(Failure::Kind::Empty, title);
    // Appears under its name only when it is complete.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) throw Failure(Failure::Kind::Disk, file.errorString());
    {
        const auto z = slides.first().slide.size();
        const double ratio = z.height / qMax(z.width, 1.0);
        const bool grid = o.perPage > 1;
        const QSizeF page = grid ? QSizeF(595, 842) : QSizeF(960, 960 * ratio);
        QPdfWriter out(&file);
        out.setTitle(title);
        out.setCreator(u"Amvon"_s);
        out.setPageSize(QPageSize(page, QPageSize::Point, QString(), QPageSize::ExactMatch));
        out.setPageMargins(QMarginsF());
        out.setResolution(1200);
        QPainter p(&out);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const double unit = 1200 / 72.0;
        p.scale(unit, unit); // points from here on
        const int columns = o.perPage <= 3 ? 1 : o.perPage <= 8 ? 2 : 3, rows = qMax(1, (o.perPage + columns - 1) / columns), count = grid ? columns * rows : 1;
        const double margin = 36, gap = 14, caption = o.groupNames ? 14 : 0, header = 26;
        const double cw = (page.width() - margin * 2 - gap * (columns - 1)) / columns, ch = (page.height() - margin * 2 - header - gap * (rows - 1)) / rows;
        auto words = [&](const QString &s, const QRectF &r, double size, bool right = false) {
            QFont f = QGuiApplication::font();
            f.setPixelSize(100);
            const double k = size / 100;
            p.save();
            p.translate(r.topLeft());
            p.scale(k, k);
            p.setFont(f);
            p.setPen(Qt::black);
            p.drawText(QRectF(0, 0, r.width() / k, r.height() / k), int(right ? Qt::AlignRight : Qt::AlignLeft) | int(Qt::AlignVCenter) | int(Qt::TextSingleLine), QFontMetricsF(f).elidedText(s, Qt::ElideRight, r.width() / k));
            p.restore();
        };
        for (qsizetype i = 0; i < slides.size(); ++i) {
            sign.check();
            tell(progress, u"Drawing slides"_s, i, slides.size());
            const auto &s = slides[i];
            const QImage image = drawn(s, grid ? 1000 : o.width, o, mediaFolder).convertToFormat(QImage::Format_RGB32);
            // Photographs would make the file enormous unless they are packed as such; flat colours stay exact.
            p.setRenderHint(QPainter::LosslessImageRendering, s.media.isEmpty());
            const int n = int(i % count);
            if (n == 0) {
                if (i > 0) out.newPage();
                if (grid) {
                    words(title, {margin, margin - 2, page.width() - margin * 2 - 60, 16}, 11);
                    words(QString::number(i / count + 1) + u" / "_s + QString::number((slides.size() + count - 1) / count), {page.width() - margin - 60, margin - 2, 60, 16}, 9, true);
                }
            }
            if (grid) {
                const double h = qMin(ch - caption, cw * ratio), w = h / ratio, x = margin + (n % columns) * (cw + gap), top = margin + header + (n / columns) * (ch + gap);
                p.drawImage(QRectF(x, top, w, h), image);
                if (o.groupNames) words(QString::number(i + 1) + u"  "_s + s.group, {x, top + h + 2, w, caption - 2}, 8);
            } else {
                const double h = s.slide.size().height * page.width() / qMax(s.slide.size().width, 1.0);
                p.drawImage(QRectF(0, (page.height() - h) / 2, page.width(), h), image);
            }
        }
    }
    if (!file.commit()) throw Failure(Failure::Kind::Disk, file.errorString());
}

} // namespace amvon
