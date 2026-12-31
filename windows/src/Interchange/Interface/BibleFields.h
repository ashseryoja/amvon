#pragma once
#include "Interchange/Bible/BibleBooks.h"
#include "Interchange/Bible/BiblePlace.h"
#include <QPointer>
#include <QQuickItem>
#include <qqmlregistration.h>

namespace amvon {

class BibleModel;

/// The fields over the lists: what stands in them, which one has the keys, and where typing leads. It moves the choice of the page; a field that is left says what is chosen. In QML: `Bible.fields`.
class BibleFields : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    /// The field with the keys; -1: none yet.
    Q_PROPERTY(int entry READ entryIndex NOTIFY changed)
    /// The field whose text leads nowhere (-1: none), and why.
    Q_PROPERTY(int troubleEntry READ troubleEntry NOTIFY changed)
    Q_PROPERTY(QString trouble READ troubleText NOTIFY changed)
    /// The same psalm has another number in the Bibles of the language that was typed.
    Q_PROPERTY(QString hint READ hintText NOTIFY changed)
    Q_PROPERTY(bool searching READ isSearching NOTIFY changed)
public:
    /// In the order Tab goes through them. `Words` stands apart.
    enum class Entry { Book, Chapter, Verse, Words };
    Q_ENUM(Entry)
    struct Trouble { Entry entry = Entry::Book; QString text; bool operator==(const Trouble &) const = default; };
    struct Hint { QString text; BiblePlace place; };
    explicit BibleFields(BibleModel *b);

    // The keys
    Q_INVOKABLE void attach(QQuickItem *field, int entry);
    /// Moves the keys to a field at once, so that nothing typed quickly after Tab gets lost. `typing`: the text to go on with.
    void focus(Entry e, const std::optional<QString> &typing = {});
    /// Back to the field that had them last.
    Q_INVOKABLE void resume() { if (entry_) focus(*entry_); }
    /// A field got the keys, by Tab or by a click.
    Q_INVOKABLE void entered(int entry);
    /// Fields that are left say what is chosen.
    void settle(std::optional<Entry> except = {});
    /// Shows a new choice in the field that has the keys.
    void refresh();
    /// A place was chosen in another way: what was typed before says nothing about it.
    void forget() { said.reset(); saidChapter = false; hint_.reset(); trouble_.reset(); }
    /// Another text was opened.
    void reset();
    /// Ctrl+C means the verse unless some letters of a field are chosen.
    bool copiesVerses() const;
    QQuickWindow *window() const;

    // Typing
    Q_INVOKABLE void typed(const QString &text, int entry) { type(text, Entry(entry)); }
    void type(const QString &s, Entry e);
    /// What was typed while the text was being read counts. False when it was nothing.
    bool typeEarly();
    /// Answers a key pressed in a field. False leaves it to the field.
    Q_INVOKABLE bool press(int key, int modifiers, int entry);
    Q_INVOKABLE void useHint();
    void find(const QString &s);
    Q_INVOKABLE void cancelSearch() { cancel(Entry::Words); }

    std::optional<Entry> entry() const { return entry_; }
    QString text(Entry e) const { return texts[int(e)]; }
    const std::optional<Trouble> &trouble() const { return trouble_; }
    const std::optional<Hint> &hint() const { return hint_; }
    /// Books that fit what is being typed. Nothing shows them all.
    const std::optional<QList<BookFinder::Match>> &matches() const { return matches_; }
    bool hasNoSuchBook() const { return matches_ && matches_->isEmpty(); }
    bool isSearching() const;
signals:
    /// Told by the page together with everything else it shows.
    void changed();
private:
    int entryIndex() const { return entry_ ? int(*entry_) : -1; }
    int troubleEntry() const { return trouble_ ? int(trouble_->entry) : -1; }
    QString troubleText() const { return trouble_ ? trouble_->text : QString(); }
    QString hintText() const { return hint_ ? hint_->text : QString(); }

    const Bible *bible() const;
    const BiblePlace &spot() const;
    /// What a field says when nobody types in it.
    QString shown(Entry e) const;
    void put(Entry e, const QString &s);
    void refuse(Entry e);
    bool hop(const QString &s);
    void typeBook(const QString &s);
    void typeChapter(const QString &s, Entry e = Entry::Chapter);
    void typeVerse(const QString &s);
    void take(int from, int to, Entry e);
    void sayPsalm();
    bool isUntouched() const;
    void leave(Entry e, bool forward);
    void enter(Entry e);
    void showOrPick(Entry then);
    void cancel(Entry e);
    void move(int d, Entry e);

    BibleModel *const page;
    QString texts[4];
    QPointer<QQuickItem> fields[4];
    std::optional<Entry> entry_, wanted;
    std::optional<QList<BookFinder::Match>> matches_;
    std::optional<Trouble> trouble_;
    std::optional<Hint> hint_;
    /// The name of the book as it was typed, and whether a chapter was typed after it.
    std::optional<QString> said, early;
    bool saidChapter = false, lineChapter = false, lineVerse = false;
};

} // namespace amvon
