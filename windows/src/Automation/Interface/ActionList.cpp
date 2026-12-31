#include "ActionList.h"
#include "Core/Words.h"
#include <QFileInfo>
#include <QRegularExpression>

namespace amvon {

using namespace Qt::StringLiterals;

namespace {
const QString files_ = u"Presentations"_s, typed = u"Text and MIDI"_s;
}

ActionList::ActionList(QObject *parent) : QObject(parent), model(AutomationModel::instance()), all(model->text.sections()), section(u"Slides"_s) { update(); }
QStringList ActionList::sectionNames() const
{
    QStringList l;
    for (const auto &s : all) l.append(s.title);
    l.insert(std::min<qsizetype>(1, l.size()), files_);
    l.append(typed);
    return l;
}
void ActionList::setSection(const QString &v) { section = v; search.clear(); inside.clear(); update(); }
void ActionList::setSearch(const QString &v) { if (v == search) return; search = v; update(); }
QString ActionList::presentationName() const { return QFileInfo(inside).completeBaseName(); }
bool ActionList::isTyped() const { return section == typed && search.isEmpty() && inside.isEmpty(); }
void ActionList::leave() { inside.clear(); update(); }

void ActionList::update()
{
    QList<RowList::Row> next;
    deeds.clear();
    const auto fits = [wanted = SearchText(search)](const QString &s) { return wanted.matches(s); };
    const auto add = [&](const QString &key, const QString &title, const QString &detail, const QString &symbol, const QVariant &slide, const std::variant<Command, QString> &deed) {
        next.append({key, {title, detail, symbol, slide, std::holds_alternative<QString>(deed)}});
        deeds.append(deed);
    };
    const auto commands = [&](const CommandText::Section &s) {
        for (qsizetype i = 0; i < s.commands.size(); ++i) if (const auto t = model->text.title(s.commands[i]); fits(t)) add(s.title + QString::number(i), t, {}, CommandText::symbol(s.commands[i]), {}, s.commands[i]);
    };
    const auto files = [&] {
        const auto *ws = model->context->workspace();
        const auto &libraries = ws->libraries();
        for (const auto &l : libraries) for (const auto &p : ws->presentations(l)) if (const auto n = QFileInfo(p).completeBaseName(); fits(n)) add(p, n, libraries.size() > 1 ? l.name : QString(), u"rectangle.on.rectangle"_s, {}, p);
    };
    const auto *d = inside.isEmpty() ? nullptr : model->text.document(inside);
    if (d) {
        for (const bool on : {true, false}) if (const auto t = on ? u"Play the timeline"_s : u"Pause the timeline"_s; fits(t)) add(on ? u"play"_s : u"pause"_s, t, {}, on ? u"play"_s : u"pause"_s, {}, Command::timeline(inside, on));
        QSet<QString> seen;
        int n = 0;
        for (const auto &s : d->sequence()) {
            if (seen.contains(s.cue.id())) continue;
            seen.insert(s.cue.id());
            ++n;
            const auto slide = s.cue.slide();
            if (!search.isEmpty() && !fits(u"%1 %2 %3"_s.arg(n).arg(s.group.name(), slide ? RemoteApi::text(*slide) : QString()))) continue;
            add(s.cue.id(), u"%1  %2"_s.arg(n).arg(s.group.name()), {}, {}, slide ? QVariant::fromValue(*slide) : QVariant(), Command::slide(inside, s.cue.id()));
        }
    } else if (!search.isEmpty()) {
        for (const auto &s : std::as_const(all)) commands(s);
        files();
    } else if (section == files_) files();
    else for (const auto &s : std::as_const(all)) if (s.title == section) commands(s);
    rows.setRows(next);
    emit changed();
}
void ActionList::choose(int row)
{
    if (row < 0 || row >= deeds.size()) return;
    const auto deed = deeds[row];
    if (const auto *c = std::get_if<Command>(&deed)) { emit picked(QVariant::fromValue(*c)); return; }
    inside = std::get<QString>(deed);
    search.clear();
    update();
}
void ActionList::pickMidi(const QString &kind, int channel, int number, int value)
{
    MidiMessage::Kind k{};
    if (!json::read(QJsonValue(kind), k)) return;
    emit picked(QVariant::fromValue(Command::midi(MidiMessage::valuesOf(MidiMessage::make(k, channel, number, value)))));
}
bool ActionList::pickBytes(const QString &text)
{
    static const QRegularExpression gap(u"[\\s,]+"_s);
    QList<int> bytes;
    for (const auto &s : text.split(gap, Qt::SkipEmptyParts)) { bool ok = false; const int b = s.toInt(&ok, 16); if (!ok || b < 0 || b > 255) return false; bytes.append(b); }
    if (bytes.isEmpty() || !MidiMessage::split(MidiMessage::bytesOf(bytes))) return false;
    emit picked(QVariant::fromValue(Command::midi(bytes)));
    return true;
}

} // namespace amvon
