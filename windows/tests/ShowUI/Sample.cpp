#include "Sample.h"
#include "Core/SlideActions.h"
#include "ShowUI/LibraryFiles.h"

namespace amvon::tests {

void fill(AppContext &c)
{
    auto &ws = *c.workspace();
    const Library main = ws.libraries().first(), evening = *LibraryFiles(&c).createLibrary(QStringLiteral("Evening"));
    const auto colors = ws.groupColors.items();
    ws.slideLabels.set({kind("Quiet", ProColor(0.35, 0.55, 0.85)), kind("Full band", ProColor(0.85, 0.45, 0.25)), kind("Repeat", ProColor(0.45, 0.7, 0.4))});
    MacroSpec lights, walk;
    lights.name = "Warm lights";
    walk.name = "Walk-in";
    ws.macros.set({lights, walk});
    TimerSpec start;
    start.name = "Start";
    ws.timers.set({start});
    PropSpec sign;
    sign.name = "Corner sign";
    sign.slide = ProSlide(ProSize{1920, 1080}).raw.encoded();
    ws.props.set({sign});
    StageLayoutSpec words, clock;
    words.name = "Words";
    clock.name = "Clock";
    ws.stageLayouts.set({words, clock});

    auto p = song("Morning river", {
        {"Verse 1", {"Morning opens over the river\nlight is walking on the stones", "Every window learns a colour\nevery street a softer tone"}},
        {"Chorus", {"Rise and carry the day\nhand in hand along the way", "Rise and carry the day"}},
        {"Verse 2", {"Evening gathers in the garden\nlamps are talking to the trees", "All the hurry of the city\nfolds itself into the breeze"}},
        {"Bridge", {"And we go on, and we go on"}}, {"Ending", {"Along the way"}}, {"Blank", {""}}}, colors);
    const QString dawn = picture(ws.mediaPath() + "/dawn.png");
    const auto at = [&](int i, const std::function<void(ProCue &)> &f) { order::change(p, {p.cues[i].id()}, f); };
    const auto act = [&](ProCue &q, const Command &x) { order::addAction(q, *actions::action(x, ws)); };
    at(0, [&](ProCue &q) { order::addAction(q, actions::startMedia(*mediafiles::item(dawn), ProSize{1600, 900})); q.setLabel(ProLabel{"Quiet", ws.slideLabels.items()[0].color}); });
    at(2, [&](ProCue &q) { act(q, Command::macro(lights.id, lights.name)); act(q, Command::timer(start.id, Command::TimerCommand::Start)); act(q, Command::clear(OutputLayer::Props)); });
    at(3, [&](ProCue &q) { q.setAdvance(ProAdvance{ProAdvance::Target::Next, 8}); q.setHotKey(ProKey::code("Q")); });
    at(5, [&](ProCue &q) { q.setEnabled(false); });
    at(6, [&](ProCue &q) {
        auto s = *q.slide();
        auto e = s.elements();
        auto f = e[0].frame();
        f.height = 60;
        e[0].setFrame(f);
        s.setElements(e);
        q.setSlide(s);
        q.setLabel(ProLabel{"Full band", ws.slideLabels.items()[1].color});
    });
    at(7, [&](ProCue &q) { order::addAction(q, actions::startMedia(MediaItem("gone", "/nowhere/gone.mov", MediaItem::Kind::Video))); });
    const auto g = groupIDs(p);
    order::addArrangement(p, "Short", QStringList{g[0], g[1], g[4]});
    const QString sunday = order::addArrangement(p, "Sunday", QStringList{g[0], g[1], g[2], g[1], g[3], g[1], g[1], g[4]});
    const auto put = [](const ProPresentation &x, const Library &l) { save(x, l.path + u'/' + x.name() + ".pro"); };
    put(p, main);
    put(song("Harbour lights", {{"Verse 1", {"Ships are sleeping in the harbour", "Ropes are humming in the wind"}}, {"Chorus", {"Keep the light on, keep the light on"}}}, colors), main);
    put(song("Paper kites", {{"Intro", {"Paper kites above the rooftops"}}, {"Verse 1", {"Strings of thread and little knots", "Up and up beyond the wires"}}}, colors), main);
    put(song(QStringLiteral("Утренний свет"), {{"Verse 1", {QStringLiteral("Тихий свет ложится на дорогу"), QStringLiteral("Город просыпается не спеша")}}, {"Chorus", {QStringLiteral("Пойте громче, пойте вместе")}}}, colors), evening);
    put(song("Welcome", {{"Intro", {"Welcome", "Doors open at ten"}}}, colors), evening);

    using C = PlaylistItem::Content;
    const auto item = [](const QString &name, const C &content) { PlaylistItem i; i.name = name; i.content = content; return i; };
    const auto entry = [&](const Library &l, const QString &n, const std::optional<QString> &a = {}) { return item(n, C::presentation(files::standard(l.path + u'/' + n + ".pro"), a)); };
    Playlist plan, archive, more;
    plan.name = "27 December";
    plan.items = {item("Before the start", C::header(ProColor(0.13, 0.55, 0.60))), entry(evening, "Welcome"), item("dawn", C::media(dawn)), item("Music", C::header(ProColor(0.82, 0.42, 0.20))),
                  entry(main, "Morning river", sunday), entry(main, "Harbour lights"), item("Closing song", C{}), entry(main, "Lost song")};
    archive.name = "20 December";
    more.name = "13 December";
    archive.folder = more.folder = QStringLiteral("December");
    ws.playlists.set({plan, archive, more});
    ws.flush();
    ws.reloadLibraries();
}

} // namespace amvon::tests
