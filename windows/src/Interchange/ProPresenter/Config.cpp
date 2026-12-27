#include "Config.h"
#include "Core/SlideActions.h"
#include "Interchange/DeckBuilder.h"
#include "Interchange/Media/MediaLink.h"
#include "Interchange/Report.h"
#include "Interchange/Work.h"
#include "Render/RichText.h"
#include <QFileInfo>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace amvon::propresenter {

namespace {
using Message = std::optional<WireMessage>;
WireMessage read(const QByteArray &d) { auto m = WireMessage::parse(d); if (!m) throw Failure(Failure::Kind::Unreadable); return *m; }
QUuid uuid(const Message &m) { const auto id = QUuid::fromString(uuidText(m)); return id.isNull() ? QUuid::createUuid() : id; }
std::optional<QUuid> known(const Message &m) { const auto id = QUuid::fromString(uuidText(m)); return id.isNull() ? std::nullopt : std::optional(id); }
qint64 integer(const Message &m, int n) { return m ? m->integer(n).value_or(0) : 0; }
QString words(const Message &m, int n) { return m ? m->string(n).value_or(QString()) : QString(); }
Message part(const Message &m, int n) { return m ? m->message(n) : std::nullopt; }
QList<WireMessage> parts(const Message &m, int n) { return m ? m->messages(n) : QList<WireMessage>(); }
/// A colour without alpha was never chosen.
std::optional<ProColor> color(const Message &m)
{
    if (!m) return std::nullopt;
    ProColor c(*m);
    if (c == ProColor(0, 0, 0, 0)) return std::nullopt;
    if (c.a == 0) c.a = 1;
    return c;
}
const ProColor plainGroup(0.35, 0.38, 0.43);
template<class A, class B> std::optional<WireMessage> either(const std::optional<A> &a, const std::optional<B> &b) { return a ? a : b; }

/// Only the duration and the kinds that exist in both programs are carried over; anything else becomes a dissolve of the same length.
std::optional<Transition> transition(const Message &m)
{
    if (!m || !(m->has(1) || m->has(3))) return std::nullopt;
    const QString name = words(m->message(3), 3).toLower();
    const double t = m->real(1).value_or(0);
    if (t == 0 || name == u"cut") return Transition{Transition::Kind::Cut, 0};
    return Transition{name.contains(u"fade") && name.contains(u"black") ? Transition::Kind::FadeThroughBlack : Transition::Kind::Dissolve, t};
}
std::optional<OutputLayer> layer(qint64 target)
{
    switch (target) {
    case 1: case 8: return OutputLayer::Audio;
    case 2: return OutputLayer::Media;
    case 3: return OutputLayer::VideoInput;
    case 4: return OutputLayer::Props;
    case 5: return OutputLayer::Slide;
    case 7: return OutputLayer::Timers;
    default: return std::nullopt;
    }
}
QString digits(int n) { return QString::number(n % 10) + u".circle"_s; }
QString clearSymbol(int n)
{
    static const char *names[] = {"xmark.circle.fill", "megaphone", "play.fill", "lightbulb", "sunglasses", "arrow.right", "target", "star", "sun.max", "bell", "paperclip", "flask", "eyeglasses", "birthday.cake", "rectangle.on.rectangle", "graduationcap", "camera.macro", "heart", "bubble.left", "speaker.wave.2", "cloud", "exclamationmark.triangle"};
    if (n >= 1 && n <= 10) return digits(n);
    return n >= 11 && n <= 32 ? QString::fromLatin1(names[n - 11]) : u"xmark.circle.fill"_s;
}
QString macroSymbol(int n)
{
    static const char *names[] = {"arrow.right", "speaker.wave.2", "bell", "lightbulb", "cloud", "birthday.cake", "exclamationmark.triangle", "flask", "camera.macro", "eyeglasses", "number", "graduationcap", "heart", "megaphone", "bubble.left", "paperclip", "play.fill", "rectangle.on.rectangle", "star", "sun.max", "sunglasses", "target", "timer", "video", "xmark.circle"};
    if (n >= 1 && n <= 10) return digits(n);
    if (n >= 11 && n <= 35) return QString::fromLatin1(names[n - 11]);
    return n >= 36 && n <= 61 ? QString(QChar(u'a' + n - 36)) + u".circle"_s : u"square.stack.3d.up"_s;
}
}

QString uuidText(const Message &m) { return words(m, 1); }

// MARK: Names

static Converted<NamedColor> named(const QByteArray &d, bool keys)
{
    Converted<NamedColor> out;
    for (const auto &g : read(d).messages(1)) {
        const auto name = g.string(2);
        if (!name) continue;
        NamedColor c{*name, color(g.message(3)).value_or(plainGroup), {}};
        if (const auto k = integer(g.message(4), 1); keys && k >= 1 && k <= 26) c.key = QString(QChar(int(64 + k)));
        out.items.append(c);
    }
    return out;
}
Converted<NamedColor> groups(const QByteArray &d) { return named(d, true); }
Converted<NamedColor> labels(const QByteArray &d) { return named(d, false); }

Converted<TimerSpec> timers(const QByteArray &d)
{
    Converted<TimerSpec> out;
    for (const auto &t : read(d).messages(3)) {
        TimerSpec s;
        s.name = t.string(2).value_or(u"Timer"_s);
        const auto c = t.message(10);
        const auto kind = TimerSpec::Kind::fromPro(c);
        if (!kind) { out.notes.append(u"Timer “"_s + s.name + u"” has an unknown type."_s); continue; }
        s.kind = *kind;
        s.id = uuid(t.message(1));
        s.allowsOverrun = c->boolean(4);
        out.items.append(s);
    }
    return out;
}

// MARK: Props, masks, stage layouts

static QHash<QString, QString> collections(const WireMessage &doc, int field)
{
    QHash<QString, QString> out;
    for (const auto &c : doc.messages(field)) for (const auto &i : c.messages(3)) out.insert(uuidText(i.message(1)).toUpper(), c.string(2).value_or(u"Default"_s));
    return out;
}
Converted<PropSpec> props(const QByteArray &d)
{
    const auto doc = read(d);
    Converted<PropSpec> out;
    const auto collection = collections(doc, 4);
    const auto common = transition(doc.message(3));
    for (const auto &cue : doc.messages(2)) {
        PropSpec p;
        p.name = cue.string(2).value_or(u"Prop"_s);
        Message slide;
        for (const auto &a : cue.messages(10)) if (!slide) slide = a.at({23, 3});
        const auto canvas = part(slide, 1);
        if (!canvas) { out.notes.append(u"Prop “"_s + p.name + u"” has no slide."_s); continue; }
        WireMessage raw;
        raw.setMessage(1, canvas);
        p.slide = raw.encoded();
        p.id = uuid(cue.message(1));
        p.collection = collection.value(text(p.id), u"Default"_s);
        const auto own = transition(slide->message(2));
        p.transition = own ? *own : common.value_or(Transition());
        if (slide->boolean(3)) p.autoClearAfter = slide->real(4);
        out.items.append(p);
    }
    return out;
}
Converted<MaskSpec> masks(const WireMessage &workspace) // by schema
{
    Converted<MaskSpec> out;
    for (const auto &m : workspace.messages(4)) {
        const auto slide = m.message(1);
        if (!slide) continue;
        WireMessage raw;
        raw.setMessage(1, slide);
        MaskSpec s;
        s.name = m.string(2).value_or(u"Mask"_s);
        s.slide = raw.encoded();
        s.id = uuid(slide->message(7));
        out.items.append(s);
    }
    return out;
}
static std::optional<StageLayoutSpec::Content> stageContent(const Message &link, const ProElement &e)
{
    using T = StageLayoutSpec::Content::Type;
    if (!link || link->fields.isEmpty()) { const QString t = plain::text(e); return t.isEmpty() ? std::nullopt : std::optional(StageLayoutSpec::Content{T::Text, t, {}}); }
    const int number = link->fields.first().number;
    const auto m = link->message(number);
    const auto just = [](T t) { return std::optional(StageLayoutSpec::Content{t, {}, {}}); };
    switch (number) {
    case 10: { // current or next slide; its text or its notes
        const bool next = integer(m, 1) == 1;
        const auto what = integer(m, 2);
        return what == 0 ? just(next ? T::NextSlideText : T::CurrentSlideText) : what == 1 ? just(next ? T::NextNotes : T::CurrentNotes) : std::nullopt;
    }
    case 3: return StageLayoutSpec::Content{T::Timer, {}, uuid(part(m, 1))};
    case 4: return just(T::Clock);
    case 5: case 29: return just(T::ChordChart);
    case 6: return StageLayoutSpec::Content{T::ScreenPreview, {}, uuid(part(m, 1))};
    case 12: return just(T::VideoCountdown);
    case 13: return just(integer(m, 1) == 1 ? T::NextSlideImage : T::CurrentSlideImage);
    case 15: return integer(m, 1) == 0 ? just(T::GroupName) : std::nullopt;
    case 17: return just(T::CurrentNotes);
    case 20: return just(T::CaptureStatus);
    case 22: return just(T::SlideCount);
    case 23: return just(T::AudioCountdown);
    case 24: return just(T::PresentationName);
    case 33: return just(T::Timecode);
    default: return std::nullopt;
    }
}
Converted<StageLayoutSpec> stageLayouts(const QByteArray &d)
{
    Converted<StageLayoutSpec> out;
    for (const auto &l : read(d).messages(2)) {
        StageLayoutSpec s;
        s.name = l.string(2).value_or(u"Stage layout"_s);
        s.id = uuid(l.message(1));
        WireMessage holder;
        holder.setMessage(1, l.message(3));
        const ProSlide slide(holder);
        s.size = slide.size();
        if (slide.drawsBackground()) s.background = slide.background();
        for (const auto &e : slide.elements()) {
            Message link;
            for (const auto &x : e.raw.messages(6)) if (!link && !(!x.fields.isEmpty() && x.fields.first().number == 9)) link = x;
            const auto content = stageContent(link, e);
            const QString place = u"Stage layout “"_s + s.name + u"”: "_s;
            if (!content) {
                if (link) out.notes.append(place + u"the box “"_s + e.name() + u"” shows something Amvon has no counterpart for."_s);
                else if (e.fillEnabled() || e.strokeEnabled()) out.notes.append(place + u"the shape “"_s + (e.name().isEmpty() ? u"without a name"_s : e.name()) + u"” is decoration and was left out."_s);
                continue;
            }
            StageLayoutSpec::Box b;
            b.content = *content;
            b.frame = e.frame();
            if (const auto id = QUuid::fromString(e.id()); !id.isNull()) b.id = id;
            if (const auto f = e.fontName()) b.font = *f;
            if (const auto z = e.fontSize()) b.size = *z;
            if (const auto c = e.textColor()) b.color = *c;
            b.alignment = int(e.alignment().value_or(ProElement::Alignment::Left));
            TextFit(e).put(b);
            s.boxes.append(b);
        }
        out.items.append(s);
    }
    return out;
}

// MARK: Clearing

Converted<ClearGroupSpec> clearGroups(const QByteArray &d)
{
    Converted<ClearGroupSpec> out;
    for (const auto &g : read(d).messages(2)) {
        ClearGroupSpec s;
        s.name = g.string(2).value_or(u"Clear"_s);
        for (const auto &t : g.messages(3)) {
            const auto target = t.integer(2).value_or(0);
            if (t.integer(4) == 1) s.layers.insert(OutputLayer::Announcements);
            else if (target == 0) { for (const auto l : allLayers) if (l != OutputLayer::Mask) s.layers.insert(l); }
            else if (const auto l = layer(target)) s.layers.insert(*l);
            else out.notes.append(u"Clear group “"_s + s.name + u"” also clears the logo layer, which Amvon does not have."_s);
        }
        s.id = uuid(g.message(1));
        s.stopsTimelines = g.has(9);
        s.symbol = clearSymbol(int(g.integer(6).value_or(0)));
        out.items.append(s);
    }
    return out;
}

// MARK: Macros. Definitions follow the schema; how slides refer to them was checked on real files.

static QString actionName(const ProAction &a)
{
    static const QHash<int, QString> names{{1, u"Stage layout"_s}, {2, u"Media"_s}, {3, u"Timer"_s}, {4, u"Device command"_s}, {5, u"Clear"_s}, {6, u"Prop"_s}, {7, u"Mask"_s}, {8, u"Message"_s}, {11, u"Slide"_s}, {14, u"Presentation"_s}, {18, u"Look"_s}, {19, u"Audio input"_s},
        {20, u"Audio playlist"_s}, {21, u"Media playlist"_s}, {22, u"Slide destination"_s}, {23, u"Macro"_s}, {24, u"Clear group"_s}};
    return a.name().isEmpty() ? names.value(a.typeCode(), u"type "_s + QString::number(a.typeCode())) : a.name();
}
static QList<Command> commands(const ProAction &a, const MediaOf &media)
{
    if (!a.isEnabled()) return {};
    const auto &r = a.raw;
    using T = Command::TimerCommand;
    auto target = [&](int first, int second) { return known(part(r.message(first), second)); };
    switch (a.typeCode()) {
    case 1: {
        QList<Command> l;
        for (const auto &s : a.stageAssignments()) { const auto x = QUuid::fromString(s.screenID), y = QUuid::fromString(s.layoutID); if (!x.isNull() && !y.isNull()) l.append(Command::stageLayout(x, y)); }
        return l;
    }
    case 2: { const auto m = media(a); return !m ? QList<Command>() : QList<Command>{m->kind == MediaItem::Kind::Audio ? Command::audio(*m) : Command::media(*m)}; }
    case 3: {
        const auto t = target(25, 4);
        if (!t) return {};
        switch (integer(r.message(25), 2)) {
        case 0: return {Command::timer(*t, T::Start)};
        case 1: return {Command::timer(*t, T::Stop)};
        case 2: return {Command::timer(*t, T::Reset)};
        case 3: return {Command::timer(*t, T::Reset), Command::timer(*t, T::Start)};
        case 4: return {Command::timer(*t, T::Stop), Command::timer(*t, T::Reset)};
        case 5: return {Command::adjustTimer(*t, r.message(25)->real(11).value_or(0))};
        default: return {};
        }
    }
    case 4: {
        const auto m = r.at({32, 5});
        if (!m) return {};
        const auto byte = [&](int n) { return int(std::clamp<qint64>(m->integer(n).value_or(0), 0, 255)); };
        return {Command::midi({(m->integer(1).value_or(0) == 0 ? 0x90 : 0x80) | (byte(2) & 0x0F), byte(3) & 0x7F, byte(4) & 0x7F})};
    }
    case 5: {
        const auto c = r.message(26);
        if (!c) return {};
        if (c->integer(4) == 1) return {Command::clear(OutputLayer::Announcements)};
        const auto n = c->integer(2).value_or(0);
        if (n == 0) return {Command::clearAll()};
        const auto l = layer(n);
        return l ? QList<Command>{Command::clear(*l)} : QList<Command>();
    }
    case 6: { const auto t = target(28, 3); return t ? QList<Command>{Command::prop(*t, true)} : QList<Command>(); }
    case 18: { const auto t = target(37, 1); return t ? QList<Command>{Command::look(*t)} : QList<Command>(); }
    case 23: { const auto m = a.reference(); return m ? QList<Command>{Command::macro(m->id, m->name)} : QList<Command>(); }
    case 24: { const auto t = target(41, 1); return t ? QList<Command>{Command::clearGroup(*t)} : QList<Command>(); }
    default: return {};
    }
}
Converted<MacroSpec> macros(const QByteArray &d, const MediaOf &media)
{
    const auto doc = read(d);
    Converted<MacroSpec> out;
    const auto collection = collections(doc, 3);
    auto all = doc.messages(2);
    for (const auto &c : doc.messages(3)) all += c.messages(4);
    for (const auto &m : all) {
        MacroSpec s;
        s.name = m.string(2).value_or(u"Macro"_s);
        if (const QString own = uuidText(m.message(1)); !own.isEmpty()) s.id = own;
        if (std::any_of(out.items.cbegin(), out.items.cend(), [&](const MacroSpec &x) { return x.id == s.id; })) continue;
        if (const auto c = color(m.message(3))) s.color = *c;
        s.symbol = macroSymbol(int(m.integer(6).value_or(0)));
        s.collection = collection.value(s.id.toUpper(), u"Default"_s);
        for (const auto &raw : m.messages(4)) {
            const ProAction a(raw);
            const auto c = commands(a, media);
            if (c.isEmpty()) out.notes.append(u"Macro “"_s + s.name + u"”: the action “"_s + actionName(a) + u"” has no counterpart in Amvon."_s);
            s.commands += c;
        }
        if (m.boolean(5)) out.notes.append(u"Macro “"_s + s.name + u"” runs when ProPresenter starts. Amvon does not start macros by itself."_s);
        out.items.append(s);
    }
    return out;
}
void macroUses(const ProPresentation &p, MacroUses &uses)
{
    for (const auto &c : p.cues) for (const auto &a : c.actions()) if (a.is(ProAction::Macro)) if (const auto r = a.reference(); r && !r->id.isEmpty()) ++uses[r->id.toUpper()][r->name];
}

// MARK: Screens and Looks

QString themeName(const QString &path)
{
    const QString p = path.startsWith(u"file:") ? QUrl(path).path() : QString(path).replace(u'\\', u'/');
    const auto at = p.lastIndexOf(u"/Themes/"_s, -1, Qt::CaseInsensitive);
    if (at < 0) return {};
    QString name = p.mid(at + 8);
    if (name.endsWith(u"/Theme")) name.chop(6);
    return name;
}
Screens screens(const WireMessage &w, const std::function<std::optional<ThemeReference>(const QString &, const QString &)> &theme)
{
    Screens out;
    for (const auto &s : w.messages(1)) {
        ScreenSpec n;
        n.name = s.string(1).value_or(u"Screen"_s);
        n.isStage = s.integer(2) == 2;
        n.id = uuid(s.message(7));
        if (s.boolean(8)) if (const auto c = color(s.message(6))) n.background = *c;
        QList<WireMessage> outputs;
        using A = ScreenSpec::Arrangement;
        if (const auto a = s.message(3)) outputs = a->messages(1);
        else if (const auto g = s.message(4)) { outputs = g->messages(1); n.arrangement = A{A::Type::Grid, int(std::clamp<qint64>(g->integer(2).value_or(1), 1, 100)), int(std::clamp<qint64>(g->integer(3).value_or(1), 1, 100)), 0}; } // by schema
        else if (const auto e = s.message(5)) { outputs = e->messages(2); n.arrangement = A{A::Type::EdgeBlend, 1, 1, 0.1}; out.notes.append(u"Screen “"_s + n.name + u"” joins projectors. The width of the overlap has to be set again in Amvon."_s); }
        if (!outputs.isEmpty()) if (const auto size = outputs.first().at({4, 2})) if (const double x = size->real(1).value_or(0), y = size->real(2).value_or(0); x > 0 && y > 0) n.size = {x, y};
        QList<OutputTarget> targets;
        for (const auto &p : outputs) {
            OutputTarget t;
            const auto o = p.message(14);
            const QString name = o && o->string(1) ? *o->string(1) : p.string(2).value_or(QString());
            using K = OutputTarget::Kind::Type;
            switch (integer(o, 8)) {
            case 1: t.kind = {K::Display, 0, name}; break;
            case 3: t.kind = {K::NDI, 0, name}; break;
            case 4: t.kind = {K::Syphon, 0, name}; break;
            case 5: t.kind = {K::Window, 0, {}}; break;
            case 2: out.notes.append(u"Screen “"_s + n.name + u"” goes out through the video card “"_s + name + u"”. Choose an output for it in Amvon."_s); break;
            default: break;
            }
            if (const auto u = p.message(8); u && n.arrangement.type == A::Type::Single) {
                const auto a = u->message(1), b = u->message(2);
                t.frame = {a ? a->real(1).value_or(0) : 0, a ? a->real(2).value_or(0) : 0, b ? b->real(1).value_or(1) : 1, b ? b->real(2).value_or(1) : 1};
            }
            if (p.boolean(7)) out.notes.append(u"Corner correction of screen “"_s + n.name + u"” is not carried over; set it again in Amvon."_s);
            if (const auto c = p.message(16)) for (int k = 1; k <= 5; ++k) if (c->real(k).value_or(0) != 0) { out.notes.append(u"Colour correction of screen “"_s + n.name + u"” is not carried over; set it again in Amvon."_s); break; }
            targets.append(t);
        }
        n.outputs = targets.isEmpty() ? QList<OutputTarget>{OutputTarget()} : targets;
        out.screens.append(n);
    }
    for (const auto &m : w.messages(6)) { // by schema: which layout each stage screen shows
        const QString id = uuidText(m.at({1, 1}));
        for (auto &s : out.screens) if (!text(s.id).compare(id, Qt::CaseInsensitive)) { s.stageLayout = known(m.at({2, 1})); break; }
    }
    auto look = [&](const WireMessage &l) {
        LookSpec n;
        n.name = l.string(2).value_or(u"Look"_s);
        n.id = uuid(l.message(1));
        n.transition = {Transition::Kind::Dissolve, l.real(5).value_or(0)};
        for (const auto &s : l.messages(3)) {
            LookSpec::Screen x;
            x.layers = {OutputLayer::Audio};
            const std::pair<int, OutputLayer> shown[] = {{3, OutputLayer::VideoInput}, {4, OutputLayer::Media}, {7, OutputLayer::Slide}, {9, OutputLayer::Announcements}, {10, OutputLayer::Props}, {11, OutputLayer::Timers}};
            for (const auto &[field, l2] : shown) if (s.boolean(field)) x.layers.insert(l2);
            if (const auto m = known(s.message(8))) { x.mask = *m; x.layers.insert(OutputLayer::Mask); }
            if (const auto f = s.message(5); f && f->string(1)) {
                x.theme = theme(*f->string(1), uuidText(s.message(6)));
                if (!x.theme) out.notes.append(u"Look “"_s + n.name + u"” uses a theme that was not found, so that screen shows songs in their own style."_s);
            }
            n.screens.insert(uuid(s.message(1)), x);
        }
        return n;
    };
    for (const auto &l : w.messages(2)) out.looks.append(look(l));
    if (const auto l = w.message(3)) {
        LookSpec live = look(*l);
        const auto origin = known(l->message(4));
        qsizetype same = -1;
        for (qsizetype i = 0; i < out.looks.size(); ++i) if (same < 0 && origin && out.looks[i].id == *origin && out.looks[i].screens == live.screens) same = i;
        if (same >= 0) { out.liveLook = out.looks[same].id; out.looks.move(same, 0); }
        else {
            // Changed since it was picked from the list: kept as a look of its own, first, because the first one is used at start.
            if (std::any_of(out.looks.cbegin(), out.looks.cend(), [&](const LookSpec &x) { return x.name == live.name; })) live.name += u" (in use)"_s;
            out.liveLook = live.id;
            out.looks.prepend(live);
        }
    }
    return out;
}

// MARK: Playlists

/// The path of a stored location, as it was written there.
static std::optional<QString> filePath(const Message &m)
{
    if (!m) return std::nullopt;
    if (const auto s = m->string(1)) {
        if (!s->startsWith(u"file:")) return s;
        MediaReference r;
        r.url = QUrl(*s);
        const QString p = r.path();
        return p.isEmpty() ? *s : p;
    }
    return m->string(2);
}
static std::optional<PlaylistItem> entry(const WireMessage &i, const QString &playlist, QStringList &notes, int depth = 0)
{
    using C = PlaylistItem::Content;
    PlaylistItem n;
    n.name = i.string(2).value_or(QString());
    auto make = [&](const C &c) { n.id = uuid(i.message(1)); n.content = c; return std::optional(n); };
    const QString place = u"Playlist “"_s + playlist + u"”: "_s;
    if (const auto h = i.message(3)) {
        if (h->has(2)) notes.append(place + u"the actions on the header “"_s + n.name + u"” were left out."_s);
        return make(C::header(color(h->message(1)).value_or(ProColor(0.5, 0.5, 0.5))));
    }
    if (const auto p = i.message(4)) { const auto a = p->message(2); return make(C::presentation(filePath(p->message(1)).value_or(QString()), a ? a->string(1) : std::nullopt)); }
    if (const auto c = i.message(5)) {
        std::optional<ProMedia> m;
        for (const auto &a : c->messages(10)) if (!m) m = ProAction(a).media();
        const auto r = m && m->raw.message(2) ? medialink::reference(*m->raw.message(2)) : std::nullopt;
        const auto path = r ? std::optional(medialink::here(*r)) : m ? filePath(m->raw.message(2)) : std::nullopt;
        if (!path) { notes.append(place + u"“"_s + n.name + u"” is neither a presentation nor a media file."_s); return std::nullopt; }
        return make(C::media(*path));
    }
    if (i.has(6) || i.has(8)) {
        for (const auto &inner : {i.at({6, 2}), i.at({8, 1})}) if (inner && depth < 20) if (const auto e = entry(*inner, playlist, notes, depth + 1)) return e;
        return make(C{});
    }
    notes.append(place + u"“"_s + n.name + u"” is of an unknown kind."_s);
    return std::nullopt;
}
Converted<Playlist> playlists(const QByteArray &d)
{
    Converted<Playlist> out;
    std::function<void(const WireMessage &, const QStringList &)> walk = [&](const WireMessage &p, const QStringList &path) {
        if (path.size() > 60) return;
        const QString name = p.string(2).value_or(u"Playlist"_s);
        const auto kind = p.integer(3);
        if (const auto children = p.message(12)) {
            const bool isRoot = kind == 4 || (path.isEmpty() && !kind);
            for (const auto &c : children->messages(1)) walk(c, isRoot ? path : path + QStringList{name});
            if (!p.has(13)) return;
        }
        for (const auto &c : p.messages(9)) walk(c, path + QStringList{name});
        if (kind == 4 || kind == 2) return;
        if (p.has(14) || kind == 3) out.notes.append(u"Playlist “"_s + name + u"” follows a folder on disk. Only the items it had were copied."_s);
        const auto items = parts(p.message(13), 1);
        int announced = 0;
        for (const auto &i : items) announced += integer(i.message(4), 3) == 1;
        if (announced > 0) out.notes.append(u"Playlist “"_s + name + u"”: "_s + plural(announced, "presentation") + (announced == 1 ? u" is"_s : u" are"_s) + u" set to play on the announcements layer. Amvon keeps this in the presentation itself; right-click one to change it."_s);
        Playlist t;
        t.name = name;
        t.id = uuid(p.message(1));
        if (!path.isEmpty()) t.folder = path.join(u'/');
        for (const auto &i : items) if (const auto e = entry(i, name, out.notes)) t.items.append(*e);
        out.items.append(t);
    };
    if (const auto root = read(d).message(3)) {
        for (const auto &c : parts(root->message(12), 1)) walk(c, {});
        for (const auto &c : root->messages(9)) walk(c, {});
    }
    return out;
}
Converted<MediaPlaylist> mediaPlaylists(const QByteArray &d, bool audio)
{
    Converted<MediaPlaylist> out;
    std::function<void(const WireMessage &, const QStringList &)> walk = [&](const WireMessage &p, const QStringList &path) {
        if (path.size() > 60) return;
        const QString name = p.string(2).value_or(u"Media"_s);
        for (const auto &c : parts(p.message(12), 1) + p.messages(9)) walk(c, path + QStringList{name});
        if (p.integer(3) == 2 || p.integer(3) == 4) return;
        MediaPlaylist list;
        list.name = name;
        list.isAudio = audio;
        list.id = uuid(p.message(1));
        if (!path.isEmpty()) list.folder = path.join(u'/');
        int effects = 0;
        for (const auto &i : parts(p.message(13), 1)) {
            std::optional<ProAction> action;
            for (const auto &a : parts(i.message(5), 10)) if (!action && ProAction(a).media()) action = ProAction(a);
            auto item = action ? mediaItem(*action, i.string(2)) : std::nullopt;
            if (!item) { out.notes.append(u"“"_s + i.string(2).value_or(u"An item"_s) + u"” in “"_s + name + u"” is not a file (for example a camera or a stream)."_s); continue; }
            item->id = uuid(i.message(1));
            const auto m = *action->media();
            for (const auto &e : parts(either(m.raw.at({5, 1}), m.raw.at({6, 1})), 12)) if (e.boolean(2)) { ++effects; break; }
            list.items.append(*item);
        }
        if (effects > 0) out.notes.append(u"“"_s + name + u"”: the effects of "_s + plural(effects, "file") + u" were left out, because their strength is measured differently."_s);
        out.items.append(list);
    };
    if (const auto root = read(d).message(3)) for (const auto &c : parts(root->message(12), 1) + root->messages(9)) walk(c, {});
    return out;
}
std::optional<MediaItem> mediaItem(const ProAction &a, const std::optional<QString> &name)
{
    const auto m = a.media();
    const auto file = m ? m->raw.message(2) : std::nullopt;
    const auto place = file ? medialink::reference(*file) : std::nullopt;
    if (!place) return std::nullopt;
    MediaItem::Kind kind;
    switch (m->content()) {
    case ProMedia::Content::Audio: kind = MediaItem::Kind::Audio; break;
    case ProMedia::Content::Video: kind = MediaItem::Kind::Video; break;
    case ProMedia::Content::Image: kind = MediaItem::Kind::Image; break;
    default: return std::nullopt;
    }
    const QString path = medialink::here(*place);
    MediaItem i(name.value_or(QFileInfo(place->name()).completeBaseName()), path, kind);
    const auto &r = m->raw;
    const auto drawing = either(r.at({5, 1}), r.at({6, 1})), transport = either(r.at({6, 3}), r.at({4, 2})), sound = either(r.at({4, 1}), r.at({6, 2}));
    MediaOptions o;
    if (drawing) {
        const auto s = drawing->integer(1).value_or(0);
        i.scaling = s == 1 ? MediaScaling::Fill : s == 2 ? MediaScaling::Stretch : drawing->boolean(16) ? MediaScaling::FitWithBlur : MediaScaling::Fit;
        o.flipHorizontal = drawing->boolean(3);
        o.flipVertical = drawing->boolean(4);
    }
    if (transport) {
        i.playback = transport->integer(12).value_or(0) == 0 ? PlaybackMode::Stop : PlaybackMode::Loop;
        i.inPoint = transport->real(2).value_or(0);
        const auto out = transport->real(3), end = transport->real(11);
        if (out && end && *out > 0 && *out < *end - 0.01) i.outPoint = *out;
        if (const auto n = transport->integer(14).value_or(0); transport->integer(12) == 2 && n > 0) o.loopCount = int(qMin<qint64>(n, 1000000));
        if (transport->boolean(9)) o.fadeIn = transport->real(7);
        if (transport->boolean(10)) o.fadeOut = transport->real(8);
    }
    if (sound) if (const auto v = sound->real(1)) i.volume = qBound(0.0, *v, 1.0);
    if (const auto v = r.at({6, 4}); v && v->boolean(5)) o.softLoop = v->real(6).value_or(0);
    const auto cue = a.raw.message(20);
    i.isForeground = integer(cue, 10) == 1;
    for (const auto &x : parts(cue, 12)) if (const auto t = x.real(2)) { MediaMarker k; k.time = *t; k.name = x.string(4).value_or(QString()); k.id = uuid(x.message(1)); o.markers.append(k); }
    std::stable_sort(o.markers.begin(), o.markers.end(), [](const MediaMarker &x, const MediaMarker &y) { return x.time < y.time; });
    i.setSettings(o);
    return i;
}

} // namespace amvon::propresenter
