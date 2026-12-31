#include "TextPage.h"
#include "Pages.h"
#include "Core/Desktop.h"
#include "Interchange/DeckBuilder.h"
#include "Interchange/Files/Documents.h"
#include "Interchange/Files/Exporter.h"

using namespace Qt::StringLiterals;

namespace amvon {

using Level = Report::Level;

DraftModel::DraftModel(PagesModel *p) : pages(p)
{
    wait.setSingleShot(true);
    wait.setInterval(150);
    connect(&wait, &QTimer::timeout, this, &DraftModel::update);
    connect(this, &DraftModel::changed, &wait, qOverload<>(&QTimer::start));
    connect(this, &DraftModel::changed, this, &DraftModel::slidesChanged);
}
QString DraftModel::name(const LyricDeck &d) const
{
    if (const QString t = title.trimmed(); !t.isEmpty()) return t;
    if (d.title) return *d.title;
    if (!d.sections.isEmpty() && !d.sections[0].slides.isEmpty()) for (const auto &t : d.sections[0].slides[0]) if (!t.isEmpty()) return t.section(u'\n', 0, 0).left(60);
    return u"Untitled"_s;
}
void DraftModel::update()
{
    auto &m = pages->model;
    const auto theme = m.themeSlide(m.options().lyricTheme);
    struct Made { LyricDeck deck; QList<RowList::Row> rows; };
    const int mine = ++round;
    QHash<QString, QVariant> old;
    for (const auto &r : list.rows()) old.insert(r.key, r.values[0]);
    work::run(this, {}, [text = text, second = second, o = m.options().lyrics, theme, groups = m.ws().groupColors.items(), old] {
        Made x{lyrics::parse(text, second, o), {}};
        if (x.deck.slideCount() == 0) return x;
        auto p = DeckBuilder(theme, groups).presentation({}, x.deck);
        p.setSelectedArrangementID(std::nullopt);
        QHash<QString, int> seen;
        const size_t look = theme ? qHash(theme->raw.encoded()) : 0;
        for (const auto &s : exporter::slides(p, {}, {}, {})) {
            QStringList words;
            for (const auto &e : s.slide.elements()) if (const QString t = plain::text(e); !t.isEmpty()) words.append(e.name() + u'\t' + t);
            // A slide with the same words is the same slide, so typing draws only the one that changed.
            const QString content = QString::number(qHash(words.join(u'\n'), look), 36), key = content + u'.' + QString::number(++seen[content]);
            for (auto &w : words) w = w.section(u'\t', 1);
            x.rows.append({key, {old.value(key, QVariant::fromValue(s.slide)), s.group, words.join(u", "_s)}});
        }
        return x;
    }, [this, mine](const Made &x) { if (mine != round) return; made = x.deck; list.setRows(x.rows); emit slidesChanged(); });
}
void DraftModel::appear() { if (const QString q = launch::option("--query"); !q.isEmpty() && text.isEmpty()) try { text = textimport::text(q); emit changed(); } catch (const Failure &) {} }
void DraftModel::load()
{
    desktop::Choice c;
    c.title = u"Choose a text, RTF or Word file"_s;
    c.kinds = u"Texts"_s;
    c.endings = textimport::extensions();
    desktop::choose(c, [this](const QStringList &l) {
        const QString path = l.value(0);
        work::run(this, {}, [path] { return textimport::text(path); }, [this, path](const QString &t) {
            text = t;
            if (title.isEmpty()) title = QFileInfo(path).completeBaseName();
            emit changed();
        }, [this, path](const QString &why) { Report r(u"Text from a file"_s); r.add(Level::Failed, QFileInfo(path).fileName(), why); pages->job(u"text"_s)->setReport(r); });
    });
}
void DraftModel::create()
{
    auto &m = pages->model;
    const auto deck = lyrics::parse(text, second, m.options().lyrics);
    if (deck.slideCount() == 0) return;
    const QString called = name(deck), library = m.library();
    pages->job(u"text"_s)->run(u"Making slides"_s, [this, deck, called, library, theme = m.themeSlide(m.options().lyricTheme), groups = m.ws().groupColors.items(), ws = &m.ws()](const ProgressReport &, const StopSign &) -> std::optional<Report> {
        Report r(u"New presentation"_s);
        const auto p = DeckBuilder(theme, groups).presentation(called, deck);
        try {
            const QString path = work::onMain([&] { return addPresentation(*ws, p, library); });
            r.add(Level::Done, u"“"_s + QFileInfo(path).completeBaseName() + u"”"_s, plural(deck.slideCount(), "slide") + u" in “"_s + library + u"”."_s);
            r.opens = r.location = path;
            work::onMain([&] { title = text = second = QString(); emit changed(); });
        } catch (const Failure &e) { r.add(Level::Failed, called, e.text()); }
        return r;
    });
}

} // namespace amvon
