#include "PowerPoint.h"
#include "Core/Workspace.h"
#include "Documents.h"
#include "Interchange/Media/MediaLink.h"
#include "Interchange/Report.h"
#include "Interchange/Xml.h"
#include "Interchange/Zip.h"
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <cmath>

using namespace Qt::StringLiterals;

namespace amvon {

namespace {
constexpr double emu = 12700;

std::optional<double> number(const QString &s)
{
    bool ok = false;
    const double v = s.toDouble(&ok);
    return ok && std::isfinite(v) ? std::optional(qBound(-1e12, v, 1e12)) : std::nullopt;
}
QString attribute(const XmlNode *n, const QString &name) { return n ? n->attribute(name) : QString(); }
const XmlNode *at(const XmlNode *n, std::initializer_list<QStringView> path) { return n ? n->at(path) : nullptr; }
const XmlNode *first(const XmlNode *n, QStringView name) { return n ? n->first(name) : nullptr; }

std::optional<ProColor> hex(const QString &s)
{
    bool ok = false;
    const int v = s.size() == 6 ? s.toInt(&ok, 16) : 0;
    return ok ? std::optional(ProColor((v >> 16 & 255) / 255.0, (v >> 8 & 255) / 255.0, (v & 255) / 255.0)) : std::nullopt;
}
std::optional<ProRect> rect(const XmlNode *x, QStringView off = u"off", QStringView ext = u"ext")
{
    const auto *a = first(x, off), *b = first(x, ext);
    if (!a || !b) return std::nullopt;
    const auto px = number(a->attribute(u"x"_s)), py = number(a->attribute(u"y"_s)), w = number(b->attribute(u"cx"_s)), h = number(b->attribute(u"cy"_s));
    if (!px || !py || !w || !h) return std::nullopt;
    return ProRect{*px, *py, *w, *h};
}
double rotation(const XmlNode &n) { return number(attribute(n.at({u"spPr", u"xfrm"}), u"rot"_s)).value_or(0) / 60000; }

struct Transform {
    double sx = 1, sy = 1, dx = 0, dy = 0;
    ProRect rect(const ProRect &r) const { return {r.x * sx + dx, r.y * sy + dy, r.width * sx, r.height * sy}; }
};
struct Context { QString slide, layout, master, theme; };
struct Paragraph {
    const XmlNode *props = nullptr;
    int level = 0;
    QList<std::pair<QString, const XmlNode *>> runs;
    QString plain() const { QString s; for (const auto &r : runs) s += r.first; return s; }
};
using Shapes = QList<const XmlNode *>;

const XmlNode *holder(const XmlNode &n) { return n.at({u"nvSpPr", u"nvPr", u"ph"}); }
QString holderType(const XmlNode *ph) { return ph && ph->has(u"type"_s) ? ph->attribute(u"type"_s) : u"body"_s; }
bool isFooter(const XmlNode *ph) { const QString t = attribute(ph, u"type"_s); return t == u"dt" || t == u"ftr" || t == u"sldNum"; }

/// Shapes of a tree in drawing order, opening groups.
void collect(const XmlNode *tree, Shapes &out)
{
    if (!tree) return;
    for (const auto &c : tree->children) {
        if (c->name == u"sp") out.append(c.get());
        else if (c->name == u"grpSp") collect(c.get(), out);
        else if (c->name == u"AlternateContent") collect(c->first(u"Fallback"), out);
    }
}
Shapes shapes(const XmlNode *tree) { Shapes l; collect(tree, l); return l; }

QList<Paragraph> paragraphs(const XmlNode &n)
{
    QList<Paragraph> out;
    if (const auto *body = n.first(u"txBody")) for (const auto *p : body->all(u"p")) {
        Paragraph x;
        x.props = p->first(u"pPr");
        x.level = qBound(0, attribute(x.props, u"lvl"_s).toInt(), 8);
        for (const auto &r : p->children) {
            if (r->name == u"r" || r->name == u"fld") { const auto *t = r->first(u"t"); x.runs.append({t ? t->text : QString(), r->first(u"rPr")}); }
            else if (r->name == u"br") x.runs.append({QString(QChar(0x2028)), r->first(u"rPr")});
        }
        out.append(x);
    }
    return out;
}
QString words(const XmlNode &n, QChar between = u'\n') { QStringList l; for (const auto &p : paragraphs(n)) l.append(p.plain()); return l.join(between); }

class Deck {
public:
    Deck(const ZipReader &zip, const QString &name, const StopSign &sign, const ProgressReport &progress, Staged &staged) : zip(zip), name(name), sign(sign), progress(progress), staged(staged) {}
    powerpoint::Result build(const QString &title, SlideMode mode, const DeckBuilder &builder);
private:
    const ZipReader &zip;
    const QString name;
    const StopSign sign;
    const ProgressReport progress;
    Staged &staged;
    struct Relation { QString type, target; };
    using Relations = QMap<QString, Relation>;
    QHash<QString, std::shared_ptr<const XmlNode>> xml;
    QHash<QString, Relations> links;
    QMap<QString, int> unsupported;
    QHash<QString, QString> written;
    double scale = 1;
    ProSize canvas{1920, 1080};

    // Parts
    const XmlNode *part(const QString &path);
    const Relations &relations(const QString &path);
    QString related(const QString &path, QStringView type);
    Context resolve(const QString &slide);

    // Slides
    ProCue textCue(const XmlNode &s, const DeckBuilder &b);
    ProCue layoutCue(const XmlNode &s, const Context &c, const DeckBuilder &b);
    QList<ProElement> walk(const XmlNode *tree, const QString &path, const Context &c, const Transform &t, bool decorationOnly, const DeckBuilder &b);
    const XmlNode *placeholder(const XmlNode *ph, const QString &path);
    std::optional<ProRect> inherited(const XmlNode *ph, const Context &c);
    ProRect place(const ProRect &r) const { return {r.x * scale, r.y * scale, r.width * scale, r.height * scale}; }
    std::optional<ProElement> shape(const XmlNode &n, const ProRect &frame, const XmlNode *ph, const Context &c);
    ProElement plainBox(const QString &name, const QString &text, const ProRect &frame, const DeckBuilder &b);
    std::optional<ProElement> picture(const QString &id, const QString &path, const ProRect &area, bool fills, const QString &name, const DeckBuilder &b);
    RichText styled(const QList<Paragraph> &paras, const Shapes &layers, const XmlNode *ph, const Context &c);

    // Colours
    std::optional<ProColor> color(const XmlNode *n, const Context &c);
    std::optional<ProColor> named(const QString &name, const Context &c);
};

// MARK: Parts

const XmlNode *Deck::part(const QString &path)
{
    if (path.isEmpty()) return nullptr;
    if (const auto i = xml.constFind(path); i != xml.constEnd()) return i->get();
    std::shared_ptr<const XmlNode> n;
    try { if (zip.entry(path)) n = XmlNode::parse(zip.data(path)); } catch (const Failure &) {}
    xml.insert(path, n);
    return n.get();
}
const Deck::Relations &Deck::relations(const QString &path)
{
    if (const auto i = links.constFind(path); i != links.constEnd()) return *i;
    const qsizetype cut = path.lastIndexOf(u'/');
    const QString folder = path.left(qMax<qsizetype>(cut, 0)), file = path.mid(cut + 1);
    Relations out;
    if (const auto *root = part(folder + u"/_rels/"_s + file + u".rels"_s)) for (const auto *r : root->all(u"Relationship")) {
        const QString id = r->attribute(u"Id"_s), t = r->attribute(u"Target"_s);
        if (r->attribute(u"TargetMode"_s) == u"External" || id.isEmpty() || t.isEmpty()) continue;
        QStringList parts = t.startsWith(u'/') ? QStringList() : folder.split(u'/');
        for (const auto &p : t.split(u'/')) { if (p.isEmpty() || p == u".") continue; if (p == u"..") { if (!parts.isEmpty()) parts.removeLast(); } else parts.append(p); }
        out.insert(id, {r->attribute(u"Type"_s).section(u'/', -1), parts.join(u'/')});
    }
    return *links.insert(path, out);
}
QString Deck::related(const QString &path, QStringView type) { if (!path.isEmpty()) for (const auto &r : relations(path)) if (r.type == type) return r.target; return {}; }
Context Deck::resolve(const QString &slide)
{
    Context c{slide, related(slide, u"slideLayout"), {}, {}};
    c.master = related(c.layout, u"slideMaster");
    c.theme = related(c.master, u"theme");
    return c;
}

// MARK: Building

powerpoint::Result Deck::build(const QString &title, SlideMode mode, const DeckBuilder &builder)
{
    const QString main = u"ppt/presentation.xml"_s;
    const auto *root = part(main);
    if (!root) throw Failure(Failure::Kind::Unreadable, name);
    const auto rel = relations(main);
    QStringList slides;
    if (const auto *l = root->first(u"sldIdLst")) for (const auto *s : l->all(u"sldId")) if (const auto i = rel.constFind(s->attribute(u"r:id"_s)); i != rel.constEnd()) slides.append(i->target);
    if (slides.isEmpty()) throw Failure(Failure::Kind::Empty, name);
    if (slides.size() > 2000) throw Failure(Failure::Kind::TooLarge, name);
    const auto *size = root->first(u"sldSz");
    const double w = qMax(number(attribute(size, u"cx"_s)).value_or(12192000), 1.0), h = qMax(number(attribute(size, u"cy"_s)).value_or(6858000), 1.0);
    DeckBuilder b = builder;
    if (mode == SlideMode::Layout) { b.size = {1920, qBound(1.0, std::round(1920 * h / w), 20000.0)}; b.theme.reset(); }
    canvas = b.size;
    scale = b.size.width / w;
    QList<ProCue> cues;
    int broken = 0;
    for (qsizetype i = 0; i < slides.size(); ++i) {
        sign.check();
        tell(progress, u"Reading slides"_s, i, slides.size());
        const auto *s = part(slides[i]);
        if (!s) { ++broken; continue; }
        ProCue cue = mode == SlideMode::Layout ? layoutCue(*s, resolve(slides[i]), b) : textCue(*s, b);
        if (s->attribute(u"show"_s) == u"0") cue.setEnabled(false);
        if (const auto *n = part(related(slides[i], u"notesSlide"))) {
            QStringList t;
            for (const auto *x : shapes(n->at({u"cSld", u"spTree"}))) if (attribute(holder(*x), u"type"_s) == u"body") t.append(words(*x));
            const QString notes = t.join(u'\n').replace(QChar(0x2028), u'\n').trimmed();
            if (!notes.isEmpty()) if (auto slide = cue.slide()) {
                TextStyle style;
                style.character.size = 24;
                style.character.color = ProColor::black();
                slide->setNotesRTF(RichText(notes, style).rtf());
                cue.setSlide(slide);
            }
        }
        cues.append(cue);
    }
    if (cues.isEmpty()) throw Failure(Failure::Kind::Unreadable, name);
    QStringList notes;
    for (auto i = unsupported.cbegin(); i != unsupported.cend(); ++i) notes.append(counted(i.value()) + u" × "_s + i.key() + u" could not be carried over."_s);
    if (broken > 0) notes.append(plural(broken, "slide") + u" could not be read."_s);
    return {b.presentation(title, QList<DeckBuilder::Section>{{u"Slides"_s, cues}}), notes};
}
ProCue Deck::textCue(const XmlNode &s, const DeckBuilder &b)
{
    QStringList lines;
    for (const auto *sp : shapes(s.at({u"cSld", u"spTree"}))) if (!isFooter(holder(*sp))) if (const QString t = words(*sp).trimmed(); !t.isEmpty()) lines.append(t);
    return b.cue(lines.isEmpty() ? QList<DeckBuilder::Box>() : b.boxes({{u"Original"_s, lines.join(u'\n')}}));
}
ProCue Deck::layoutCue(const XmlNode &s, const Context &c, const DeckBuilder &b)
{
    QList<ProElement> elements;
    ProColor fill = ProColor::white();
    // Background: the slide's own, otherwise the layout's, otherwise the master's.
    for (const auto &path : {c.slide, c.layout, c.master}) {
        const auto *bg = at(part(path), {u"cSld", u"bg"});
        if (!bg) continue;
        if (const auto *p = bg->first(u"bgPr")) {
            const QString blip = attribute(p->at({u"blipFill", u"blip"}), u"r:embed"_s);
            std::optional<ProElement> e;
            if (!blip.isEmpty()) e = picture(blip, path, ProRect{0, 0, canvas.width, canvas.height}, true, u"Background"_s, b);
            if (e) elements.append(*e);
            else if (const auto x = color(p->first(u"solidFill"), c)) fill = *x;
            else if (const auto *g = p->at({u"gradFill", u"gsLst", u"gs"})) { if (const auto y = color(g, c)) fill = *y; }
        } else if (const auto x = color(bg->first(u"bgRef"), c)) fill = *x;
        break;
    }
    // Decoration of the master and layout, without their placeholders.
    if (s.attribute(u"showMasterSp"_s) != u"0") for (const auto &path : {c.master, c.layout}) {
        if (path.isEmpty() || (path == c.master && attribute(part(c.layout), u"showMasterSp"_s) == u"0")) continue;
        elements += walk(at(part(path), {u"cSld", u"spTree"}), path, c, {}, true, b);
    }
    elements += walk(s.at({u"cSld", u"spTree"}), c.slide, c, {}, false, b);
    return b.cue(elements, fill, QString(), false);
}

QList<ProElement> Deck::walk(const XmlNode *tree, const QString &path, const Context &c, const Transform &t, bool decorationOnly, const DeckBuilder &b)
{
    QList<ProElement> out;
    if (!tree) return out;
    for (const auto &child : tree->children) {
        const XmlNode &n = *child;
        if (n.name == u"sp" || n.name == u"cxnSp") {
            const auto *ph = holder(n);
            if (ph && (decorationOnly || isFooter(ph))) continue;
            auto r = rect(n.at({u"spPr", u"xfrm"}));
            if (!r) r = inherited(ph, c);
            if (r) if (const auto e = shape(n, place(t.rect(*r)), ph, c)) out.append(*e);
        } else if (n.name == u"pic") {
            auto r = rect(n.at({u"spPr", u"xfrm"}));
            if (!r) r = inherited(n.at({u"nvPicPr", u"nvPr", u"ph"}), c);
            const QString id = attribute(n.at({u"blipFill", u"blip"}), u"r:embed"_s);
            if (!r || id.isEmpty()) continue;
            const QString title = attribute(n.at({u"nvPicPr", u"cNvPr"}), u"name"_s);
            if (auto e = picture(id, path, place(t.rect(*r)), false, title.isEmpty() ? u"Picture"_s : title, b)) { if (const double a = rotation(n)) e->setRotation(a); out.append(*e); }
            if (n.at({u"nvPicPr", u"nvPr", u"videoFile"})) ++unsupported[u"embedded video"_s];
        } else if (n.name == u"grpSp") {
            const auto *x = n.at({u"grpSpPr", u"xfrm"});
            Transform inner = t;
            const auto r = rect(x), in = rect(x, u"chOff", u"chExt");
            if (r && in && in->width > 0 && in->height > 0) {
                const double sx = r->width / in->width, sy = r->height / in->height;
                inner = {t.sx * sx, t.sy * sy, t.dx + (r->x - in->x * sx) * t.sx, t.dy + (r->y - in->y * sy) * t.sy};
            }
            out += walk(&n, path, c, inner, decorationOnly, b);
        } else if (n.name == u"graphicFrame") {
            const auto r = rect(n.first(u"xfrm"));
            if (!r) continue;
            if (const auto *table = n.at({u"graphic", u"graphicData", u"tbl"})) {
                QStringList rows;
                for (const auto *row : table->all(u"tr")) { QStringList cells; for (const auto *cell : row->all(u"tc")) cells.append(words(*cell, u' ')); rows.append(cells.join(u'\t')); }
                const QString text = rows.join(u'\n');
                if (!text.trimmed().isEmpty()) { out.append(plainBox(u"Table"_s, text, place(t.rect(*r)), b)); ++unsupported[u"table grid (its text was kept)"_s]; }
            } else ++unsupported[attribute(n.at({u"graphic", u"graphicData"}), u"uri"_s).endsWith(u"chart") ? u"chart"_s : u"SmartArt or embedded object"_s];
        } else if (n.name == u"AlternateContent") out += walk(n.first(u"Fallback"), path, c, t, decorationOnly, b);
    }
    return out;
}

/// The placeholder a slide's box refers to, in the layout or master.
const XmlNode *Deck::placeholder(const XmlNode *ph, const QString &path)
{
    const auto *tree = ph ? at(part(path), {u"cSld", u"spTree"}) : nullptr;
    if (!tree) return nullptr;
    const auto like = [](const QString &t) { return t == u"ctrTitle" ? u"title"_s : t == u"subTitle" || t == u"obj" ? u"body"_s : t; };
    const auto all = shapes(tree);
    if (ph->has(u"idx"_s)) for (const auto *n : all) if (const auto *h = holder(*n); h && h->attribute(u"idx"_s) == ph->attribute(u"idx"_s)) return n;
    for (const auto *n : all) if (const auto *h = holder(*n); h && like(holderType(h)) == like(holderType(ph))) return n;
    return nullptr;
}
std::optional<ProRect> Deck::inherited(const XmlNode *ph, const Context &c)
{
    for (const auto &p : {c.layout, c.master}) if (const auto r = rect(at(placeholder(ph, p), {u"spPr", u"xfrm"}))) return r;
    return std::nullopt;
}

std::optional<ProElement> Deck::shape(const XmlNode &n, const ProRect &frame, const XmlNode *ph, const Context &c)
{
    const auto *pr = n.first(u"spPr");
    const QString title = attribute(n.at({u"nvSpPr", u"cNvPr"}), u"name"_s);
    Shapes layers{&n};
    for (const auto &p : {c.layout, c.master}) if (const auto *x = placeholder(ph, p)) layers.append(x);
    const auto paras = paragraphs(n);
    bool hasText = false;
    for (const auto &p : paras) hasText |= !p.plain().isEmpty();
    auto fill = color(first(pr, u"solidFill"), c);
    if (!first(pr, u"noFill")) {
        if (!fill) fill = color(at(pr, {u"gradFill", u"gsLst", u"gs"}), c);
        if (const auto *r = n.at({u"style", u"fillRef"}); !fill && r && !first(pr, u"gradFill") && r->attribute(u"idx"_s) != u"0") fill = color(r, c);
    }
    const auto *line = first(pr, u"ln");
    const auto stroke = first(line, u"noFill") ? std::nullopt : color(first(line, u"solidFill"), c);
    if (!(hasText || fill || stroke) || !(frame.width > 0 || frame.height > 0)) return std::nullopt;
    ProElement e(title, frame, hasText ? std::optional<QByteArray>(QByteArray()) : std::nullopt);
    if (hasText) {
        styled(paras, layers, ph, c).store(e);
        QString anchor;
        for (const auto *l : layers) if (anchor.isEmpty()) anchor = attribute(l->at({u"txBody", u"bodyPr"}), u"anchor"_s);
        e.setVerticalAlignment(anchor == u"ctr" ? ProElement::VerticalAlignment::Middle : anchor == u"b" ? ProElement::VerticalAlignment::Bottom : ProElement::VerticalAlignment::Top);
        e.setTextScaling(ProElement::Scaling::FontDown); // fonts differ between programs, and cut-off text is worse than smaller text
    }
    e.setFillEnabled(fill.has_value());
    if (fill) e.setFillColor(fill);
    if (stroke) { e.setStrokeEnabled(true); e.setStrokeColor(*stroke); e.setStrokeWidth(qMax(1.0, number(attribute(line, u"w"_s)).value_or(9525) * scale)); }
    if (const double a = rotation(n)) e.setRotation(a);
    const QString geometry = attribute(first(pr, u"prstGeom"), u"prst"_s);
    if (geometry == u"ellipse") e.raw.edit({1, 8, 3}, [](WireMessage &m) { m.setInt(1, 2); });
    else if (geometry == u"roundRect") e.raw.edit({1, 8, 3}, [](WireMessage &m) { m.setInt(1, 11); m.edit({2}, [](WireMessage &r) { r.setReal(1, 0.33); }); });
    return e;
}
ProElement Deck::plainBox(const QString &title, const QString &text, const ProRect &frame, const DeckBuilder &b)
{
    DeckBuilder box = b;
    box.font = u"ArialMT"_s;
    return box.element({title, text, frame, 36, ProElement::Alignment::Left, ProElement::VerticalAlignment::Top});
}
std::optional<ProElement> Deck::picture(const QString &id, const QString &path, const ProRect &area, bool fills, const QString &title, const DeckBuilder &b)
{
    const QString target = relations(path).value(id).target;
    const auto *entry = target.isEmpty() ? nullptr : zip.entry(target);
    if (!entry) { ++unsupported[u"linked picture"_s]; return std::nullopt; }
    const QString file = files::safeName(target.section(u'/', -1)), ending = QFileInfo(file).suffix();
    if (!pictureimport::extensions().contains(ending.toLower())) { ++unsupported[u"picture in the format "_s + ending.toUpper()]; return std::nullopt; }
    const QString local = staged.folder + u'/' + file;
    if (!written.contains(target)) { zip.extract(*entry, local, sign); written.insert(target, staged.target + u'/' + file); }
    const auto size = mediafacts::pictureSize(local);
    if (!size) { ++unsupported[u"damaged picture"_s]; return std::nullopt; }
    ProElement e = b.picture(QUrl::fromLocalFile(written.value(target)), *size, title, fills, area);
    if (!fills) e.setFrame(area);
    return e;
}

// MARK: Text

RichText Deck::styled(const QList<Paragraph> &paras, const Shapes &layers, const XmlNode *ph, const Context &c)
{
    const QString type = ph ? holderType(ph) : QString();
    const auto *styles = at(part(c.master), {u"txStyles", type == u"title" || type == u"ctrTitle" ? QStringView(u"titleStyle") : !ph ? QStringView(u"otherStyle") : QStringView(u"bodyStyle")});
    const double shrink = number(attribute(layers.first()->at({u"txBody", u"bodyPr", u"normAutofit"}), u"fontScale"_s)).value_or(100000) / 100000;
    const auto shapeColor = color(layers.first()->at({u"style", u"fontRef"}), c);
    RichText out;
    for (qsizetype i = 0; i < paras.size(); ++i) {
        const auto &p = paras[i];
        const QString key = u"lvl%1pPr"_s.arg(p.level + 1);
        // Nearest first: paragraph, the shape's list style, layout, master, master text styles.
        Shapes chain;
        auto add = [&](const XmlNode *n) { if (n) chain.append(n); };
        add(p.props);
        for (const auto *l : layers) add(l->at({u"txBody", u"lstStyle", key}));
        add(first(styles, key));
        ParagraphStyle paragraph;
        QString side;
        for (const auto *x : chain) if (side.isEmpty()) side = x->attribute(u"algn"_s);
        paragraph.alignment = side == u"ctr" ? ProElement::Alignment::Center : side == u"r" ? ProElement::Alignment::Right : side == u"just" ? ProElement::Alignment::Justified : ProElement::Alignment::Left;
        auto style = [&](const XmlNode *r) {
            Shapes all;
            if (r) all.append(r);
            for (const auto *x : chain) if (const auto *d = x->first(u"defRPr")) all.append(d);
            const auto value = [&](const QString &n) { for (const auto *x : all) if (x->has(n)) return x->attribute(n); return QString(); };
            const auto isOn = [&](const QString &n) { const QString v = value(n); return v == u"1" || v == u"true"; };
            QString family;
            for (const auto *x : all) if (family.isEmpty()) family = attribute(x->first(u"latin"), u"typeface"_s);
            if (family.isEmpty()) family = u"+mn-lt"_s;
            if (family.startsWith(u'+')) family = attribute(at(part(c.theme), {u"themeElements", u"fontScheme", family.startsWith(u"+mj") ? QStringView(u"majorFont") : QStringView(u"minorFont"), u"latin"}), u"typeface"_s);
            QString font = family.isEmpty() ? QString() : fontbook::postScriptName(family);
            if (font.isEmpty() || fontbook::styleOf(font).isEmpty()) font = u"ArialMT"_s;
            TextStyle s;
            s.paragraph = paragraph;
            s.character.font = fontbook::withTraits(font, isOn(u"b"_s), isOn(u"i"_s));
            s.character.size = qBound(4.0, number(value(u"sz"_s)).value_or(1800) / 100 * shrink * emu * scale, 4000.0);
            auto ink = r ? color(r->first(u"solidFill"), c) : std::nullopt;
            if (!ink) ink = shapeColor;
            for (const auto *x : all) if (!ink) ink = color(x->first(u"solidFill"), c);
            if (!ink) ink = named(u"tx1"_s, c);
            s.character.color = ink.value_or(ProColor::black());
            if (const QString u = attribute(r, u"u"_s); !u.isEmpty() && u != u"none") s.character.underline = 1;
            return s;
        };
        const XmlNode *bullets = nullptr;
        for (const auto *x : chain) if (!bullets && (x->first(u"buNone") || x->first(u"buChar") || x->first(u"buAutoNum"))) bullets = x;
        if (bullets && !bullets->first(u"buNone") && !p.plain().trimmed().isEmpty()) {
            QString mark = attribute(bullets->first(u"buChar"), u"char"_s);
            // Signs of picture fonts mean nothing in other fonts.
            if (!mark.isEmpty() && (mark[0].unicode() >= 0xF000 || mark[0].isSurrogate())) mark = u"•"_s;
            if (mark.isEmpty()) { int k = 1; for (qsizetype j = 0; j < i; ++j) if (paras[j].level == p.level && !paras[j].plain().isEmpty()) ++k; mark = QString::number(k) + u'.'; }
            out.append(RichText(mark + u' ', style(p.runs.isEmpty() ? nullptr : p.runs.first().second)));
        }
        for (const auto &[text, props] : p.runs) if (!text.isEmpty()) out.append(RichText(text, style(props)));
        if (i < paras.size() - 1) out.append(RichText(u"\n"_s, style(p.runs.isEmpty() ? nullptr : p.runs.last().second)));
    }
    return out;
}

// MARK: Colours

std::optional<ProColor> Deck::color(const XmlNode *n, const Context &c)
{
    if (!n) return std::nullopt;
    for (const auto &x : n->children) {
        std::optional<ProColor> k;
        const QString v = x->attribute(u"val"_s);
        if (x->name == u"srgbClr") k = hex(v);
        else if (x->name == u"sysClr") { k = hex(x->attribute(u"lastClr"_s)); if (!k) k = v == u"windowText" ? ProColor::black() : ProColor::white(); }
        else if (x->name == u"schemeClr") k = named(v, c);
        else if (x->name == u"prstClr") {
            static const QHash<QString, ProColor> known{{u"black"_s, ProColor::black()}, {u"white"_s, ProColor::white()}, {u"red"_s, ProColor(1, 0, 0)}, {u"blue"_s, ProColor(0, 0, 1)}, {u"green"_s, ProColor(0, 0.5, 0)}, {u"yellow"_s, ProColor(1, 1, 0)}};
            if (const auto i = known.constFind(v); i != known.constEnd()) k = *i;
        }
        if (!k) continue;
        auto amount = [&](QStringView name) -> std::optional<double> { const auto a = number(attribute(x->first(name), u"val"_s)); return a ? std::optional(qBound(0.0, *a / 100000, 10.0)) : std::nullopt; };
        auto each = [&](const std::function<double(double)> &f) { k->r = qBound(0.0, f(k->r), 1.0); k->g = qBound(0.0, f(k->g), 1.0); k->b = qBound(0.0, f(k->b), 1.0); };
        // Luminance changes; close enough to PowerPoint for flat colours.
        if (const auto m = amount(u"lumMod")) each([m](double q) { return q * *m; });
        if (const auto o = amount(u"lumOff")) each([o](double q) { return q + *o; });
        if (const auto s = amount(u"shade")) each([s](double q) { return q * *s; });
        if (const auto t = amount(u"tint")) each([t](double q) { return 1 - (1 - q) * *t; });
        if (const auto a = amount(u"alpha")) k->a = qMin(*a, 1.0);
        return k;
    }
    return std::nullopt;
}
std::optional<ProColor> Deck::named(const QString &name, const Context &c)
{
    static const QHash<QString, QString> usual{{u"tx1"_s, u"dk1"_s}, {u"tx2"_s, u"dk2"_s}, {u"bg1"_s, u"lt1"_s}, {u"bg2"_s, u"lt2"_s}};
    const auto *map = first(part(c.master), u"clrMap");
    const QString key = map && map->has(name) ? map->attribute(name) : usual.value(name, name);
    const auto *n = at(part(c.theme), {u"themeElements", u"clrScheme", key});
    if (!n) return key == u"lt1" ? std::optional(ProColor::white()) : key == u"dk1" ? std::optional(ProColor::black()) : std::nullopt;
    const auto k = hex(attribute(n->first(u"srgbClr"), u"val"_s));
    return k ? k : hex(attribute(n->first(u"sysClr"), u"lastClr"_s));
}
}

powerpoint::Result powerpoint::read(const QString &path, SlideMode mode, const DeckBuilder &builder, const QString &mediaFolder, const StopSign &sign, const ProgressReport &progress)
{
    const QFileInfo i(path);
    std::unique_ptr<ZipReader> zip;
    try { zip = std::make_unique<ZipReader>(path); } catch (const Failure &e) {
        if (e.kind != Failure::Kind::NotAnArchive) throw;
        // Files with a password and those from before 2007 are containers of another kind.
        QFile f(path);
        const bool isOld = f.open(QIODevice::ReadOnly) && f.read(4) == QByteArray("\xD0\xCF\x11\xE0", 4);
        throw Failure(isOld ? Failure::Kind::Locked : Failure::Kind::Unreadable, i.fileName());
    }
    zip->checkPaths();
    Staged staged(mediaFolder, files::safeName(i.completeBaseName()));
    auto r = Deck(*zip, i.fileName(), sign, progress, staged).build(i.completeBaseName(), mode, builder);
    staged.finish();
    return r;
}

} // namespace amvon
