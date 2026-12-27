#pragma once
#include "BibleLists.h"
#include "Core/RowList.h"
#include "Interchange/Bible/ScriptureLook.h"
#include "Model.h"
#include <QPointer>
#include <QQuickItem>
#include <QTimer>

class QMimeData;

namespace amvon {

class BibleLook;
class SiteModel;

/// The Bible page: a place in the text that is chosen by keys alone, and what of it is on the screen. In QML: `Bible`.
class BibleModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Bible)
    QML_SINGLETON
    Q_PROPERTY(bool hasBibles READ hasBibles NOTIFY changed)
    Q_PROPERTY(bool hasText READ hasText NOTIFY changed)
    Q_PROPERTY(QString problem READ problemText NOTIFY changed)
    Q_PROPERTY(bool adding READ isAdding NOTIFY changed)
    Q_PROPERTY(int entry READ entryIndex NOTIFY changed)
    /// The chosen place, as it is written.
    Q_PROPERTY(QString title READ chosenTitle NOTIFY changed)
    Q_PROPERTY(QString bookName READ bookName NOTIFY changed)
    Q_PROPERTY(bool hasVerses READ hasVerses NOTIFY changed)
    /// The field whose text leads nowhere (-1: none), and why.
    Q_PROPERTY(int troubleEntry READ troubleEntry NOTIFY changed)
    Q_PROPERTY(QString trouble READ troubleText NOTIFY changed)
    Q_PROPERTY(QString hint READ hintText NOTIFY changed)
    Q_PROPERTY(bool noSuchBook READ hasNoSuchBook NOTIFY changed)
    Q_PROPERTY(bool gathering READ isGathering NOTIFY changed)
    Q_PROPERTY(bool isPicked READ isPicked NOTIFY changed)
    /// The gathered places: [title].
    Q_PROPERTY(QStringList picks READ pickTitles NOTIFY changed)
    /// How many slides were just put on the clipboard; 0: none.
    Q_PROPERTY(int copied READ copiedCount NOTIFY changed)
    Q_PROPERTY(bool saved READ hasSaved NOTIFY changed)
    Q_PROPERTY(bool searching READ isSearching NOTIFY changed)
    Q_PROPERTY(int total READ hitTotal NOTIFY changed)
    Q_PROPERTY(bool searchesBook READ searchesBook WRITE setSearchesBook NOTIFY changed)
    /// What is on the screen: a place of this page, something else, or nothing.
    Q_PROPERTY(QString airTitle READ airTitle NOTIFY changed)
    Q_PROPERTY(QString airPart READ airPart NOTIFY changed)
    Q_PROPERTY(bool showsSlide READ showsSlide NOTIFY changed)
    /// The window with the look of verses is open over the page.
    Q_PROPERTY(bool editsLook READ editsLook WRITE setEditsLook NOTIFY editsLookChanged)
    /// The chosen verses as they will look.
    Q_PROPERTY(QVariant sample READ sampleSlide NOTIFY changed)
    /// [{id, name, site}] of all translations; the identifiers of the open ones.
    Q_PROPERTY(QVariantList shelf READ shelfRows NOTIFY shelfChanged)
    Q_PROPERTY(QString firstID READ firstID NOTIFY changed)
    Q_PROPERTY(QString secondID READ secondID NOTIFY changed)
    Q_PROPERTY(QString firstSite READ firstSite NOTIFY changed)
    Q_PROPERTY(QAbstractItemModel *books READ booksModel CONSTANT)
    Q_PROPERTY(QAbstractItemModel *chapters READ chaptersModel CONSTANT)
    Q_PROPERTY(QAbstractItemModel *verses READ versesModel CONSTANT)
    Q_PROPERTY(QAbstractItemModel *hits READ hitsModel CONSTANT)
    Q_PROPERTY(QAbstractItemModel *history READ historyModel CONSTANT)
    Q_PROPERTY(QObject *look READ lookObject CONSTANT)
    Q_PROPERTY(QObject *site READ siteObject CONSTANT)
public:
    /// The fields, in the order Tab goes through them. `Words` stands apart.
    enum class Entry { Book, Chapter, Verse, Words };
    Q_ENUM(Entry)
    /// A place that people see now.
    struct Air { VerseSpot spot; int part = 1, parts = 1, index = 0; bool operator==(const Air &) const = default; };
    struct Trouble { Entry entry = Entry::Book; QString text; bool operator==(const Trouble &) const = default; };
    struct Hint { QString text; VerseSpot spot; };
    static inline const QString mode = QStringLiteral("bible");

    explicit BibleModel(InterchangeModel *m);
    ~BibleModel() override;
    static BibleModel *create(QQmlEngine *, QJSEngine *);
    InterchangeModel *const model;
    std::unique_ptr<BibleLook> look;
    std::unique_ptr<SiteModel> site;

    // Translations
    /// Reads the text once. The app does it soon after the start, so the page opens at once.
    void start(std::function<void()> then = {});
    void useFirst(const std::optional<QUuid> &id, std::function<void()> then = {});
    void useSecond(const std::optional<QUuid> &id, std::function<void()> then = {});
    Q_INVOKABLE void useText(const QString &id) { useFirst(QUuid(id)); }
    Q_INVOKABLE void useSecondText(const QString &id) { useSecond(id.isEmpty() ? std::optional<QUuid>() : QUuid(id)); }
    /// A new translation is opened at once: next to the open one if it is in another language, otherwise in its place.
    void take(const BibleInfo &i, std::function<void()> then = {});
    /// The text of a translation was replaced. What is on air stays as it is.
    void reload(const QUuid &id, std::function<void()> then = {});
    void add(const QStringList &paths, std::function<void()> then = {});
    Q_INVOKABLE void drop(const QList<QUrl> &urls);
    Q_INVOKABLE void chooseFile();
    Q_INVOKABLE void chooseFolder();
    Q_INVOKABLE void removeText(const QString &id);

    // Fields
    Q_INVOKABLE void attach(QQuickItem *field, int entry);
    /// Moves the keys to a field at once, so that nothing typed quickly after Tab gets lost. `typing`: the text to go on with.
    void focus(Entry e, const std::optional<QString> &typing = {});
    Q_INVOKABLE void focusField(int entry) { focus(Entry(entry)); }
    /// The page is there: the keys go to the book, or to the words while there are results.
    Q_INVOKABLE void appear();
    /// New lists bring the chosen place into sight.
    Q_INVOKABLE void reveal();
    /// A field got the keys, by Tab or by a click.
    Q_INVOKABLE void entered(int entry);
    Q_INVOKABLE void typed(const QString &text, int entry) { type(text, Entry(entry)); }
    void type(const QString &s, Entry e);
    /// Answers a key pressed in a field. False leaves it to the field.
    Q_INVOKABLE bool press(int key, int modifiers, int entry);
    Q_INVOKABLE void useHint();
    Q_INVOKABLE void cancelSearch() { cancel(Entry::Words); }

    // Choosing
    Q_INVOKABLE void chooseBook(const QString &code, bool keys = true);
    Q_INVOKABLE void chooseChapter(int n, bool keys = true);
    Q_INVOKABLE void chooseVerse(int n, bool upTo = false);
    /// The next or previous verse. The screen goes along when it shows the chosen one.
    Q_INVOKABLE void go(int d);
    /// A reference from the list of earlier ones.
    Q_INVOKABLE bool open(const QString &reference);
    Q_INVOKABLE void clickBook(const QString &code);
    Q_INVOKABLE void clickVerse(int n, int modifiers = 0);
    Q_INVOKABLE void clickHit(int row, int modifiers = 0);
    Q_INVOKABLE void clickHistory(const QString &reference, int modifiers = 0);
    /// Two clicks bring a verse to the screen, but not while places are gathered.
    Q_INVOKABLE void doubleClick(int modifiers = 0) { if (!picks_ && !(modifiers & Qt::ControlModifier)) show(); }

    // Several places
    Q_INVOKABLE void gather(bool on);
    /// Adds the chosen place to the others, or takes it out again.
    Q_INVOKABLE void pick();
    Q_INVOKABLE void unpick(int row);
    /// Puts the gathered places, or the chosen one, on the clipboard: as slides in the look of verses for any presentation, as words for other programs.
    Q_INVOKABLE void copy();
    /// From the menu of a verse: the gathered places if there are any, otherwise this verse or the chosen ones around it.
    Q_INVOKABLE void copyAt(int verse) { if ((!picks_ || picks_->isEmpty()) && !spot_.holds(verse)) chooseVerse(verse); copy(); }
    /// The same for tests, which keep it to themselves.
    std::unique_ptr<QMimeData> copied(int *slides = nullptr);
    /// Ctrl+C means the verse unless some letters of a field are chosen.
    bool copiesVerses() const;
    QQuickWindow *window() const;

    // On the screen
    /// Puts the chosen verses on the screen. `atEnd`: the last slide of a verse that needs several.
    Q_INVOKABLE void show(bool atEnd = false);
    /// The next or previous slide after the one on the screen, over the end of a chapter too.
    Q_INVOKABLE void step(int d);
    Q_INVOKABLE void clear();
    /// The words of a slide were put together differently: what is on the screen follows.
    void renew();
    /// The look changed. The screens follow by themselves, unless the verse on air now needs another number of slides.
    void refit();
    Q_INVOKABLE void forgetHistory();
    /// The chosen verses as a presentation in the library, to prepare a sermon.
    Q_INVOKABLE void save();
    Q_INVOKABLE void openSaved();
    struct Sample { ProSlide slide; int parts = 1; };
    std::optional<Sample> sample(const VerseSpot &s) const;
    /// The shortest and the longest verse of the open chapter, to see what limits of the size do.
    VerseSpot extreme(bool longest) const;
    /// A way to put verses together was changed in the options.
    Q_INVOKABLE void setOption(const QString &name, const QVariant &value);
    template<class F> void changeOptions(F f) { model->change([&](InterchangeSettings &s) { f(s.scripture); }); touch(); }
    const ScriptureOptions &options() const { return model->options().scripture; }

    // What is where
    const BibleText &first() const { return first_; }
    const BibleText &second() const { return second_; }
    const VerseSpot &spot() const { return spot_; }
    const std::optional<Air> &air() const { return air_; }
    const std::optional<QList<VerseSpot>> &picks() const { return picks_; }
    std::optional<Entry> entry() const { return entry_; }
    const std::optional<Trouble> &troubled() const { return trouble_; }
    const std::optional<Hint> &hinted() const { return hint_; }
    const std::optional<QList<BookFinder::Match>> &matches() const { return matches_; }
    const QList<BibleSearch::Hit> &found() const { return hits_; }
    int hitTotal() const { return total; }
    int hitRow() const { return hit; }
    QString text(Entry e) const { return texts[int(e)]; }
    QString title(const VerseSpot &s) const;
    bool isGathering() const { return picks_.has_value(); }
    bool isPicked() const { return picks_ && spots::has(spot_, *picks_); }
    bool isAdding() const { return adding; }
    bool isSearching() const { return texts[3].trimmed().size() > 1; }
    int copiedCount() const { return copied_; }
    /// The file the last `save` made.
    const QString &savedPath() const { return saved_; }
    const QString &problemText() const { return problem; }
    bool searchesBook() const { return onlyBook; }
    void setSearchesBook(bool v) { if (v == onlyBook) return; onlyBook = v; search(); touch(); }
    bool editsLook() const { return editing; }
    void setEditsLook(bool v) { if (v == editing) return; editing = v; emit editsLookChanged(); }
    const Bible::Book *book() const { return first_ ? first_->bible.book(spot_.book) : nullptr; }
    VerseList *versesModel() const { return verseList; }
    /// Brings lists and properties up to date now instead of in a moment.
    void update();
signals:
    void changed();
    void shelfChanged();
    void editsLookChanged();
    /// A row of a list should come into sight: `all`, with its surroundings.
    void revealBook(int row);
    void revealChapter(int row);
    void revealVerse(int row);
    void revealHit(int row);
    void textReplaced();
private:
    friend class BibleLook;
    /// What decides how a chapter becomes slides.
    struct Key {
        QString bible, second;
        ScriptureOptions options;
        std::optional<ProSlide> theme;
        std::optional<ProSize> size;
        std::optional<scripturelook::Room> room;
        bool operator==(const Key &) const = default;
    };
    /// A chapter opened as a presentation.
    struct Deck {
        Key key;
        QString book;
        int chapter = 1;
        std::optional<std::pair<int, int>> together;
        QPointer<PresentationDocument> document;
        QList<ScriptureSlide> slides;
        QList<ChapterSlides::Place> places;
        QStringList ids;
    };

    bool hasBibles() const { return !model->shelf.list.items().isEmpty(); }
    bool hasText() const { return first_ != nullptr; }
    int entryIndex() const { return entry_ ? int(*entry_) : -1; }
    QString chosenTitle() const { return title(spot_); }
    QString bookName() const { return book() ? book()->name : QString(); }
    bool hasVerses() const { return !rows(spot_).isEmpty(); }
    int troubleEntry() const { return trouble_ ? int(trouble_->entry) : -1; }
    QString troubleText() const { return trouble_ ? trouble_->text : QString(); }
    QString hintText() const { return hint_ ? hint_->text : QString(); }
    bool hasNoSuchBook() const { return matches_ && matches_->isEmpty(); }
    QStringList pickTitles() const;
    bool hasSaved() const { return !saved_.isEmpty(); }
    QString airTitle() const { return air_ ? title(air_->spot) : QString(); }
    QString airPart() const;
    bool showsSlide() const { return model->context->live()->slide().has_value(); }
    QVariant sampleSlide() const;
    QVariantList shelfRows() const;
    QString firstID() const { return first_ ? amvon::text(first_->info.id) : QString(); }
    QString secondID() const { return second_ ? amvon::text(second_->info.id) : QString(); }
    QString firstSite() const;
    QAbstractItemModel *booksModel() const { return bookList; }
    QAbstractItemModel *chaptersModel() const { return chapterList; }
    QAbstractItemModel *hitsModel() const { return hitList; }
    QAbstractItemModel *historyModel() const { return historyList; }
    QObject *lookObject() const;
    QObject *siteObject() const;

    void touch();
    void setSpot(const VerseSpot &s);
    void load(const std::optional<QUuid> &id, std::function<void(BibleText)> then);
    void settleSpot();
    Bible::Chapter rows(const VerseSpot &s) const;
    std::optional<Bible::Verse> row(int n, const VerseSpot &s) const;
    /// Verses that are translated together are chosen together.
    void whole(VerseSpot &s) const;
    VerseSpot startOf(const QString &book, int chapter) const;
    int firstChapter(const Bible::Book &b) const;
    Passage passage(const VerseSpot &s) const;
    QString shown(Entry e) const;
    static QString label(const VerseSpot &s);
    void put(Entry e, const QString &s);
    void settle(std::optional<Entry> except);
    void refresh();
    void refuse(Entry e);
    bool hop(const QString &s);
    void typeBook(const QString &s);
    void typeChapter(const QString &s, Entry e = Entry::Chapter);
    void typeVerse(const QString &s);
    void pickVerses(int a, int z, Entry e);
    void sayPsalm();
    bool isUntouched() const { return air_ && air_->spot == spot_ && texts[2] == label(spot_); }
    void leave(Entry e, bool forward);
    void enter(Entry e);
    void cancel(Entry e);
    void move(int d, Entry e);
    void forgetTyped();
    void extend(int d);
    std::optional<VerseSpot> neighbour(const VerseSpot &s, int d) const;
    void left(const QList<VerseSpot> &p) { if (p.isEmpty()) picks_.reset(); else picks_ = p; touch(); }
    void clicked(int modifiers) { if (modifiers & Qt::ControlModifier) gather(true); pick(); }
    void find(const QString &s);
    void search();
    void take(const BibleSearch::Hit &h);

    Key key() const;
    ScriptureOptions slideOptions() const;
    scripture::Excess excess() const;
    DeckBuilder airBuilder() const;
    DeckBuilder builder() const;
    Deck deck(const VerseSpot &s);
    std::optional<std::pair<int, int>> together(const VerseSpot &s) const;
    std::optional<std::pair<Deck, int>> again(const Air &a);
    void follow();
    void place(int i, bool chosen = false);
    void remember();

    BibleText first_, second_;
    QString problem, saved_;
    bool adding = false, onlyBook = false, editing = false, started = false, waiting = false;
    VerseSpot spot_, revealed;
    /// A place that was clicked in its list. It is in sight already, so the list must not move under the pointer.
    std::optional<VerseSpot> stays;
    std::optional<QList<VerseSpot>> picks_;
    int copied_ = 0;
    std::optional<Air> air_;
    QString texts[4];
    std::optional<Entry> entry_, wanted;
    std::optional<QList<BookFinder::Match>> matches_;
    std::optional<Trouble> trouble_;
    std::optional<Hint> hint_;
    QList<BibleSearch::Hit> hits_;
    int total = 0, hit = 0, revealedHit = 0;
    bool wasFiltered = false;
    /// The name of the book as it was typed, and whether a chapter was typed after it.
    std::optional<QString> said, early;
    bool saidChapter = false, lineChapter = false, lineVerse = false;
    QPointer<QQuickItem> fields[4];
    QTimer pause;
    StopSign searchSign;
    QList<Deck> decks;
    std::optional<Deck> onAir;
    std::unique_ptr<QObject> keys;
    RowList *bookList, *chapterList, *historyList;
    VerseList *verseList;
    HitList *hitList;
};

} // namespace amvon
