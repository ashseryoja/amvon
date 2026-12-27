#include "DeckBuilder.h"
#include "Core/Workspace.h"
#include "Work.h"
#include <QDir>
#include <QRegularExpression>
#include <QSet>

using namespace Qt::StringLiterals;

namespace amvon {

DeckBuilder::DeckBuilder(const std::optional<ProSlide> &t, const QList<NamedColor> &g) : theme(t), groups(g) { if (t) size = t->size(); }

QList<DeckBuilder::Box> DeckBuilder::boxes(const QList<Named> &texts) const
{
    const double kx = size.width / 1920, ky = size.height / 1080, n = double(qMax<qsizetype>(texts.size(), 1)), h = (900 - 40 * (n - 1)) / n;
    QList<Box> out;
    for (qsizetype i = 0; i < texts.size(); ++i) out.append({texts[i].first, texts[i].second, ProRect{120 * kx, (90 + double(i) * (h + 40)) * ky, 1680 * kx, h * ky}, fontSize * ky / (n > 1 ? 1.25 : 1)});
    return out;
}
ProElement DeckBuilder::element(const Box &b) const
{
    TextStyle s;
    s.character.font = font;
    s.character.size = b.fontSize;
    s.character.color = ProColor::white();
    s.paragraph.alignment = b.alignment;
    ProElement e(b.name, b.frame, QByteArray());
    RichText(b.text, s).store(e, s);
    e.setFontName(font);
    e.setFontSize(b.fontSize);
    e.setTextColor(ProColor::white());
    e.setAlignment(b.alignment);
    e.setVerticalAlignment(b.vertical);
    e.setTextScaling(ProElement::Scaling::FontDown);
    return e;
}
ProCue DeckBuilder::cue(const QList<Box> &boxes, const QString &name) const { QList<ProElement> l; for (const auto &b : boxes) l.append(element(b)); return cue(l, std::nullopt, name); }
ProCue DeckBuilder::cue(const QList<ProElement> &elements, const std::optional<ProColor> &background, const QString &name, bool themed) const
{
    ProCue c = ProCue::blank(size);
    ProSlide s = *c.slide();
    const QString id = s.id();
    s.setElements(elements);
    if (background) { s.setBackground(*background); s.setDrawsBackground(true); }
    if (const auto &t = look ? look : theme; themed && t) {
        s = look ? theming::scripture(*t, s) : fits ? theming::fit(t, s) : theming::apply(t, s);
        s.setId(id);
        if (t->drawsBackground()) { s.setBackground(t->background()); s.setDrawsBackground(true); }
        QSet<QString> own;
        for (const auto &e : elements) own.insert(e.id());
        auto all = s.elements();
        for (auto &e : all) if (!own.contains(e.id())) e.setId(newProID()); // theme shapes repeat on every slide
        s.setElements(all);
    }
    c.setSlide(s);
    if (!name.isEmpty()) c.setName(name);
    return c;
}
ProElement DeckBuilder::picture(const QUrl &url, const ProSize &pixels, const QString &name, bool fills, const std::optional<ProRect> &area) const
{
    const ProRect a = area.value_or(ProRect{0, 0, size.width, size.height});
    const double kx = a.width / qMax(pixels.width, 1.0), ky = a.height / qMax(pixels.height, 1.0), k = fills ? qMax(kx, ky) : qMin(kx, ky), w = pixels.width * k, h = pixels.height * k;
    ProElement e(name, ProRect{a.x + (a.width - w) / 2, a.y + (a.height - h) / 2, w, h});
    e.setFillEnabled(true);
    e.setFillMedia(ProMedia(url, ProMedia::Content::Image, pixels));
    return e;
}
ProGroup DeckBuilder::group(const QString &name, const QList<ProCue> &cues) const
{
    static const QRegularExpression number(u" \\d+$"_s);
    auto find = [&](const QString &n) -> const NamedColor * { for (const auto &g : groups) if (!g.name.compare(n, Qt::CaseInsensitive)) return &g; return nullptr; };
    const QString base = QString(name).remove(number);
    const auto *known = find(name), *like = known;
    if (!like) like = find(base);
    if (!like) like = find(base + u" 1"_s);
    ProGroup g(known ? known->name : name, like ? like->color : ProColor(0.35, 0.38, 0.43));
    if (known && known->key && !known->key->isEmpty()) if (const int k = known->key->at(0).toUpper().unicode(); k >= 65 && k <= 90) g.setHotKey(k - 64);
    QStringList ids;
    for (const auto &c : cues) ids.append(c.id());
    g.setCueIDs(ids);
    return g;
}
ProPresentation DeckBuilder::presentation(const QString &name, const QList<Section> &sections, const std::optional<QList<int>> &order) const
{
    ProPresentation p(name, size);
    p.groups.clear();
    p.cues.clear();
    for (const auto &s : sections) { p.groups.append(group(s.name, s.cues)); p.cues += s.cues; }
    if (order) {
        QStringList ids;
        for (const int i : *order) if (i >= 0 && i < p.groups.size()) ids.append(p.groups[i].id());
        const ProArrangement a(u"Song order"_s, ids);
        p.arrangements = {a};
        p.setSelectedArrangementID(a.id());
    }
    return p;
}
ProPresentation DeckBuilder::presentation(const QString &name, const LyricDeck &deck) const
{
    QList<Section> all;
    for (const auto &s : deck.sections) {
        Section x{s.name, {}};
        for (const auto &t : s.slides) { QList<Named> n; for (qsizetype i = 0; i < qMin(deck.boxes.size(), t.size()); ++i) n.append({deck.boxes[i], t[i]}); x.cues.append(cue(boxes(n))); }
        all.append(x);
    }
    return presentation(name, all, deck.order);
}

QString plain::text(const ProElement &e) { return normal(RichText::plain(e)); }
QString plain::normal(const QString &s) { return QString(s).replace(QChar(0x2028), u'\n').replace(QChar(0x2029), u'\n').replace(u"\r\n"_s, u"\n"_s).replace(u'\r', u'\n').trimmed(); }

QString addPresentation(Workspace &ws, const ProPresentation &p, const QString &library)
{
    QString folder;
    for (const auto &l : ws.libraries()) if (l.name == library) folder = l.path;
    if (folder.isEmpty()) folder = ws.librariesPath() + u'/' + (library.trimmed().isEmpty() ? u"Default"_s : files::safeName(library));
    QDir().mkpath(folder);
    const QString path = files::freePath(folder, p.name(), u".pro"_s);
    QString error;
    if (!files::write(path, p.encoded(), &error)) throw Failure(Failure::Kind::Disk, error);
    ws.reloadLibraries();
    return path;
}

} // namespace amvon
