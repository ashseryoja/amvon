#pragma once
#include "Interchange/Bible/BibleShelf.h"
#include <QObject>
#include <QTimer>

namespace amvon {

/// Verses found by their words, while the words are being typed.
class WordSearch : public QObject {
    Q_OBJECT
public:
    explicit WordSearch(QObject *parent = nullptr);
    ~WordSearch() override;
    static bool isWorthIt(const QString &words) { return words.trimmed().size() > 1; }
    /// `book`: empty for all of them.
    void run(const QString &words, const BibleText &text, const QString &book = {});
    /// Keys pressed faster than the search mean its result, not the one before. Other words make them pointless.
    void whenFound(std::function<void()> act);

    const QList<BibleSearch::Hit> &hits() const { return hits_; }
    /// How many verses have the words, also those that are not listed.
    int total() const { return total_; }
    /// What is listed belongs to older words.
    bool isRunning() const { return running; }
    /// The hit Return means.
    int chosen() const { return chosen_; }
    const BibleSearch::Hit *hit() const { return chosen_ >= 0 && chosen_ < hits_.size() ? &hits_[chosen_] : nullptr; }
    void choose(const BibleSearch::Hit &h);
    /// False at the end of the list.
    bool move(int d);
signals:
    void changed();
private:
    void take(const BibleSearch::Result &r);
    QList<BibleSearch::Hit> hits_;
    int total_ = 0, chosen_ = 0;
    bool running = false;
    QList<std::function<void()>> waiting;
    std::function<void()> start;
    QTimer pause;
    StopSign sign;
};

} // namespace amvon
