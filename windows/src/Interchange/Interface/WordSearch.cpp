#include "WordSearch.h"

namespace amvon {

WordSearch::WordSearch(QObject *parent) : QObject(parent)
{
    pause.setSingleShot(true); pause.setInterval(60);
    connect(&pause, &QTimer::timeout, this, [this] { if (const auto f = std::exchange(start, {})) f(); });
}
WordSearch::~WordSearch() { sign.stop(); }

void WordSearch::run(const QString &typed, const BibleText &text, const QString &book)
{
    sign.stop(); sign = {}; pause.stop(); start = {}; waiting.clear(); chosen_ = 0;
    running = isWorthIt(typed) && text;
    if (running) {
        start = [this, words = typed.trimmed(), text, book, now = sign] {
            work::run(this, now, [text, words, book, now] { return text->search.search(words, book, 300, [now] { return now.isOn(); }); }, [this](const BibleSearch::Result &r) { take(r); });
        };
        pause.start();
    } else { hits_.clear(); total_ = 0; }
    emit changed();
}
void WordSearch::take(const BibleSearch::Result &r)
{
    hits_ = r.hits; total_ = r.total; running = false;
    emit changed();
    const auto all = std::exchange(waiting, {});
    for (const auto &act : all) act();
}
void WordSearch::whenFound(std::function<void()> act) { if (running) waiting.append(std::move(act)); else act(); }
void WordSearch::choose(const BibleSearch::Hit &h) { if (const auto i = hits_.indexOf(h); i >= 0 && i != chosen_) { chosen_ = int(i); emit changed(); } }
bool WordSearch::move(int d)
{
    if (chosen_ + d < 0 || chosen_ + d >= hits_.size()) return false;
    chosen_ += d; emit changed();
    return true;
}

} // namespace amvon
