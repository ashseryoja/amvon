#pragma once
#include "BibleLists.h"
#include "Core/RowList.h"
#include "Interchange/Bible/BiblePlace.h"
#include "Model.h"
#include "VerseSlides.h"

namespace amvon {

class BibleFields;
class BibleLook;
class SiteModel;
class WordSearch;

/// The Bible page: the texts that are open, the place chosen in them, and what of it is on the screen. In QML: `Bible`.
/// The fields, the search for words, the making of slides and the look are parts of their own.
class BibleModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Bible)
    QML_SINGLETON
    Q_PROPERTY(bool hasBibles READ hasBibles NOTIFY changed)
    Q_PROPERTY(bool hasText READ hasText NOTIFY changed)
    Q_PROPERTY(QString problem READ problemText NOTIFY changed)
    Q_PROPERTY(bool adding READ isAdding NOTIFY changed)
    /// The chosen place, as it is written.
    Q_PROPERTY(QString title READ chosenTitle NOTIFY changed)
    Q_PROPERTY(QString bookName READ bookName NOTIFY changed)
    Q_PROPERTY(bool hasVerses READ hasVerses NOTIFY changed)
    Q_PROPERTY(bool gathering READ isGathering NOTIFY changed)
    Q_PROPERTY(bool isPicked READ isPicked NOTIFY changed)
    /// The gathered places: [title].
    Q_PROPERTY(QStringList picks READ pickTitles NOTIFY changed)
    /// How many slides were just put on the clipboard; 0: none.
    Q_PROPERTY(int copied READ copiedCount NOTIFY changed)
    Q_PROPERTY(bool saved READ hasSaved NOTIFY changed)
    /// How many verses have the words, and whether they are still being looked for.
    Q_PROPERTY(int total READ hitTotal NOTIFY changed)
    Q_PROPERTY(bool looking READ isLooking NOTIFY changed)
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
    Q_PROPERTY(QObject *fields READ fieldsObject CONSTANT)
    Q_PROPERTY(QObject *look READ lookObject CONSTANT)
    Q_PROPERTY(QObject *site READ siteObject CONSTANT)
public:
    /// A place that people see now.
    struct Air { BiblePlace spot; int part = 1, parts = 1, index = 0; bool operator==(const Air &) const = default; };
    static inline const QString mode = QStringLiteral("bible");

    explicit BibleModel(InterchangeModel *m);
    ~BibleModel() override;
    static BibleModel *create(QQmlEngine *, QJSEngine *);
    InterchangeModel *const model;
    const std::unique_ptr<BibleFields> fields;
    const std::unique_ptr<WordSearch> words;
    VerseSlides slides;
    const std::unique_ptr<BibleLook> look;
    const std::unique_ptr<SiteModel> site;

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

    // The page
    /// The page is there: the keys go to the book, or to the words while there are results.
    Q_INVOKABLE void appear();
    /// New lists bring the chosen place into sight.
    Q_INVOKABLE void reveal();

    // Choosing
    /// Typing has come to this place.
    void lead(const BiblePlace &p);
    /// The same for a verse that is meant itself.
    void name(const BiblePlace &p) { lead(p); named = p; }
    Q_INVOKABLE void chooseBook(const QString &code, bool keys = true);
    Q_INVOKABLE void chooseChapter(int n, bool keys = true);
    Q_INVOKABLE void chooseVerse(int n, bool upTo = false);
    /// The next or previous verse. The screen goes along when it shows the chosen one.
    Q_INVOKABLE void go(int d);
    /// Takes one more verse, or one less.
    void extend(int d);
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
    /// The same without the clipboard, for tests.
    std::optional<VerseSlides::Clip> clip() const;

    // Looking for words
    void search();
    /// Return on a verse that was found.
    void use(const BibleSearch::Hit &h);
    void moveHit(int d);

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
    /// The shortest and the longest verse of the open chapter, to see what limits of the size do.
    BiblePlace extreme(bool longest) const { return first_ ? first_->bible.extreme(longest, spot_) : spot_; }
    /// A way to put verses together was changed in the options. What is on the screen follows at once, whatever it is and wherever it was changed.
    Q_INVOKABLE void setOption(const QString &name, const QVariant &value);
    template<class F> void changeOptions(F f) { model->change([&](InterchangeSettings &s) { f(s.scripture); }); touch(); }
    const ScriptureOptions &options() const { return model->options().scripture; }

    // What is where
    const BibleText &first() const { return first_; }
    const BibleText &second() const { return second_; }
    const BiblePlace &spot() const { return spot_; }
    const std::optional<Air> &air() const { return air_; }
    const std::optional<QList<BiblePlace>> &picks() const { return picks_; }
    QString title(const BiblePlace &p) const { return first_ ? first_->bible.title(p) : QString(); }
    bool isGathering() const { return picks_.has_value(); }
    bool isPicked() const { return picks_ && places::has(spot_, *picks_); }
    bool isAdding() const { return adding; }
    int copiedCount() const { return copied_; }
    /// The file the last `save` made.
    const QString &savedPath() const { return saved_; }
    const QString &problemText() const { return problem; }
    bool searchesBook() const { return onlyBook; }
    void setSearchesBook(bool v) { if (v == onlyBook) return; onlyBook = v; search(); }
    bool editsLook() const { return editing; }
    void setEditsLook(bool v) { if (v == editing) return; editing = v; emit editsLookChanged(); }
    const Bible::Book *book() const { return first_ ? first_->bible.book(spot_.book) : nullptr; }
    VerseList *versesModel() const { return verseList; }
    /// Something the page shows was changed: lists and properties follow in a moment, once for everything.
    void touch();
    /// The same now.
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
    bool hasBibles() const { return !model->shelf.list.items().isEmpty(); }
    bool hasText() const { return first_ != nullptr; }
    QString chosenTitle() const { return title(spot_); }
    QString bookName() const { return book() ? book()->name : QString(); }
    bool hasVerses() const { return !verses().isEmpty(); }
    int hitTotal() const;
    bool isLooking() const;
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
    QObject *fieldsObject() const;
    QObject *lookObject() const;
    QObject *siteObject() const;

    void load(const std::optional<QUuid> &id, std::function<void(BibleText)> then);
    void settleSpot();
    /// The verses of the open chapter.
    Bible::Chapter verses() const { return first_ ? first_->bible.chapter(spot_) : Bible::Chapter(); }
    void choose(const BiblePlace &p);
    void choose(const BibleSearch::Hit &h);
    /// The highlighted place, if somebody chose it.
    std::optional<BiblePlace> chosen() const { return named == spot_ ? named : std::nullopt; }
    void clicked(int modifiers, const std::optional<BiblePlace> &before);
    /// Taking out the last place ends gathering.
    void left(const QList<BiblePlace> &p) { if (p.isEmpty()) gather(false); else { picks_ = p; touch(); } }
    /// The slide was changed here, by a remote, or cleared.
    void follow();
    void followOptions();
    /// Marks what is on the screen. The choice goes along if it was there before.
    void place(int slide, bool chosen = false);
    void remember();

    BibleText first_, second_;
    QString problem, saved_;
    bool adding = false, onlyBook = false, editing = false, started = false, waiting = false;
    BiblePlace spot_, revealed;
    /// A place that was clicked in its list. It is in sight already, so the list must not move under the pointer.
    std::optional<BiblePlace> stays;
    /// The last verse that was chosen for itself, not only come to with its chapter. Ctrl+click on another one gathers it too.
    std::optional<BiblePlace> named;
    std::optional<QList<BiblePlace>> picks_;
    int copied_ = 0;
    std::optional<Air> air_;
    int revealedHit = 0;
    bool wasFiltered = false;
    std::optional<VerseSlides::Deck> onAir;
    std::unique_ptr<QObject> keys;
    RowList *bookList, *chapterList, *historyList;
    VerseList *verseList;
    HitList *hitList;
};

} // namespace amvon
