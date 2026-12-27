#include "BibleBooks.h"
#include "ArmenianLatin.h"
#include "ArmenianSpelling.h"
#include "Interchange/Lyrics.h"
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace amvon {

namespace {
struct Row { const char *code, *osis; const char16_t *english, *russian, *armenian; };
constexpr Row rows[] = {
    {"GEN", "Gen", u"Genesis,Gen,Ge,Gn", u"Бытие,Быт,Бт", u"Ծննդոց,Ծն"},
    {"EXO", "Exod", u"Exodus,Exod,Ex,Exo", u"Исход,Исх", u"Ելք,Ելից"},
    {"LEV", "Lev", u"Leviticus,Lev,Lv", u"Левит,Лев,Лв", u"Ղևտական,Ղևտացիս,Ղևտացոց,Ղևտ"},
    {"NUM", "Num", u"Numbers,Num,Nm,Nu", u"Числа,Чис,Числ,Чс", u"Թվեր,Թվոց,Թիվք"},
    {"DEU", "Deut", u"Deuteronomy,Deut,Dt,De", u"Второзаконие,Втор,Вт", u"Երկրորդ Օրենք,Բ Օրենք,2 Օրինաց,Երկրորդումն Օրինաց"},
    {"JOS", "Josh", u"Joshua,Josh,Jos", u"Иисус Навин,Нав,Иис Нав,ИсНав,Навин", u"Հեսու,Յեսու"},
    {"JDG", "Judg", u"Judges,Judg,Jdg,Jg", u"Судьи,Суд,Судей", u"Դատավորներ,Դատավորաց,Դատ"},
    {"RUT", "Ruth", u"Ruth,Rth,Ru", u"Руфь,Руф", u"Հռութ"},
    {"1SA", "1Sam", u"1 Samuel,1 Sam,1 Sa,1 Sm", u"1 Царств,1 Цар,1 Самуила", u"1 Թագավորաց,1 Թագ,1 Սամուել"},
    {"2SA", "2Sam", u"2 Samuel,2 Sam,2 Sa,2 Sm", u"2 Царств,2 Цар,2 Самуила", u"2 Թագավորաց,2 Թագ,2 Սամուել"},
    {"1KI", "1Kgs", u"1 Kings,1 Kgs,1 Ki,1 Kin", u"3 Царств,3 Цар", u"3 Թագավորաց,3 Թագ"},
    {"2KI", "2Kgs", u"2 Kings,2 Kgs,2 Ki,2 Kin", u"4 Царств,4 Цар", u"4 Թագավորաց,4 Թագ"},
    {"1CH", "1Chr", u"1 Chronicles,1 Chron,1 Chr,1 Ch", u"1 Паралипоменон,1 Пар,1 Хроник,1 Лет", u"1 Մնացորդաց,1 Մնաց"},
    {"2CH", "2Chr", u"2 Chronicles,2 Chron,2 Chr,2 Ch", u"2 Паралипоменон,2 Пар,2 Хроник,2 Лет", u"2 Մնացորդաց,2 Մնաց"},
    {"EZR", "Ezra", u"Ezra,Ezr", u"Ездра,Езд,1 Ездры,Ездры,1 Езд", u"Եզրաս,Եզր,1 Եզրաս"},
    {"NEH", "Neh", u"Nehemiah,Neh,Ne", u"Неемия,Неем,Неемии,Нм", u"Նեեմիա,Նեեմ"},
    {"EST", "Esth", u"Esther,Esth,Est", u"Есфирь,Есф,Эсфирь", u"Եսթեր,Եսթ"},
    {"JOB", "Job", u"Job,Jb", u"Иов,Иова", u"Հոբ,Յոբ"},
    {"PSA", "Ps", u"Psalm,Psalms,Ps,Psa,Pss,Psalter", u"Псалом,Псалтирь,Псалтырь,Пс,Псал,Псалмы,Псл", u"Սաղմոս,Սաղմոսներ,Սաղմոսաց,Սաղմ,Սղ"},
    {"PRO", "Prov", u"Proverbs,Prov,Pro,Prv,Pr", u"Притчи,Притч,Прит,Пр,Притчей", u"Առակներ,Առակաց,Առակ"},
    {"ECC", "Eccl", u"Ecclesiastes,Eccl,Ecc,Eccles,Qoh", u"Екклесиаст,Еккл,Екк,Ек,Екклезиаст,Экклезиаст", u"Ժողովող,Ժող"},
    {"SNG", "Song", u"Song of Songs,Song of Solomon,Song,Sng,SoS,Canticles,Cant", u"Песнь Песней,Песн,Песня Песней,Песни Песней,Песнь", u"Երգ Երգոց,Երգ,Երգոց"},
    {"ISA", "Isa", u"Isaiah,Isa,Is", u"Исаия,Ис,Исаии,Исаи,Исайя", u"Եսայի,Եսայու,Ես"},
    {"JER", "Jer", u"Jeremiah,Jer,Je", u"Иеремия,Иер,Иерем,Иеремии", u"Երեմիա,Երեմիայի,Եր"},
    {"LAM", "Lam", u"Lamentations,Lam,La", u"Плач Иеремии,Плач,Плч", u"Ողբ Երեմիայի,Երեմիայի ողբերը,Ողբ"},
    {"EZK", "Ezek", u"Ezekiel,Ezek,Ezk,Eze", u"Иезекииль,Иез,Иезекииля,Иезек", u"Եզեկիել,Եզեկ,Եզկ"},
    {"DAN", "Dan", u"Daniel,Dan,Dn,Da", u"Даниил,Дан,Даниила", u"Դանիել,Դան"},
    {"HOS", "Hos", u"Hosea,Hos,Ho", u"Осия,Ос,Осии", u"Օսեե,Ովսեե,Ովսե,Օս"},
    {"JOL", "Joel", u"Joel,Jol,Jl", u"Иоиль,Иоил,Иоиля", u"Հովել,Յովել"},
    {"AMO", "Amos", u"Amos,Amo,Am", u"Амос,Ам,Амоса", u"Ամոս,Ամովս"},
    {"OBA", "Obad", u"Obadiah,Obad,Oba,Ob", u"Авдий,Авд,Авдия", u"Աբդիա,Աբդիու"},
    {"JON", "Jonah", u"Jonah,Jon,Jnh", u"Иона,Ион,Ионы", u"Հովնան,Յովնան"},
    {"MIC", "Mic", u"Micah,Mic,Mi", u"Михей,Мих,Михея", u"Միքիա,Միք"},
    {"NAM", "Nah", u"Nahum,Nah,Nam,Na", u"Наум,Наума", u"Նաում"},
    {"HAB", "Hab", u"Habakkuk,Hab,Hb", u"Аввакум,Авв,Аввакума", u"Ամբակում,Ամբ"},
    {"ZEP", "Zeph", u"Zephaniah,Zeph,Zep,Zp", u"Софония,Соф,Софонии", u"Սոփոնիա,Սոփ"},
    {"HAG", "Hag", u"Haggai,Hag,Hg", u"Аггей,Агг,Аггея", u"Անգե"},
    {"ZEC", "Zech", u"Zechariah,Zech,Zec,Zc", u"Захария,Зах,Захарии", u"Զաքարիա,Զաք"},
    {"MAL", "Mal", u"Malachi,Mal,Ml", u"Малахия,Мал,Малахии", u"Մաղաքիա,Մաղ"},
    {"MAT", "Matt", u"Matthew,Matt,Mat,Mt", u"Матфея,Мф,Мат,Матф,Матфей,Мт,Матвея,Матвей", u"Մատթեոս,Մաթևոս,Մատթեոսի,Մաթևոսի,Մատ,Մտ"},
    {"MRK", "Mark", u"Mark,Mrk,Mk,Mar", u"Марка,Мк,Мар,Марк,Мр", u"Մարկոս,Մարկոսի,Մրկ,Մկ"},
    {"LUK", "Luke", u"Luke,Luk,Lk,Lu", u"Луки,Лк,Лук,Лука", u"Ղուկաս,Ղուկասի,Ղուկ,Ղկ"},
    {"JHN", "John", u"John,Jhn,Jn,Joh", u"Иоанна,Ин,Иоан,Иоанн,Ио,Иоа", u"Հովհաննես,Հովհաննեսի,Հովհ,Յովհաննէս,Հհ,Հով"},
    {"ACT", "Acts", u"Acts,Act,Acts of the Apostles,Ac", u"Деяния,Деян,Деяния Апостолов,Деяния святых Апостолов,Дн", u"Գործք Առաքելոց,Գործք,Գործք առաքելոց,Գործ"},
    {"ROM", "Rom", u"Romans,Rom,Ro,Rm", u"Римлянам,Рим,Рм", u"Հռոմեացիներին,Հռոմեացիս,Հռոմ,Հռ"},
    {"1CO", "1Cor", u"1 Corinthians,1 Cor,1 Co", u"1 Коринфянам,1 Кор,1 Коринф", u"1 Կորնթացիներին,1 Կորնթացիս,1 Կորնթ,1 Կոր"},
    {"2CO", "2Cor", u"2 Corinthians,2 Cor,2 Co", u"2 Коринфянам,2 Кор,2 Коринф", u"2 Կորնթացիներին,2 Կորնթացիս,2 Կորնթ,2 Կոր"},
    {"GAL", "Gal", u"Galatians,Gal,Ga", u"Галатам,Гал,Гл", u"Գաղատացիներին,Գաղատացիս,Գաղ"},
    {"EPH", "Eph", u"Ephesians,Eph,Ephes", u"Ефесянам,Еф,Ефес,Эф,Эфесянам", u"Եփեսացիներին,Եփեսացիս,Եփես,Եփ"},
    {"PHP", "Phil", u"Philippians,Phil,Php,Pp", u"Филиппийцам,Флп,Фил,Филип,Филипп,Фп", u"Փիլիպպեցիներին,Փիլիպպեցիս,Փիլիպ"},
    {"COL", "Col", u"Colossians,Col", u"Колоссянам,Кол,Колос,Колосянам", u"Կողոսացիներին,Կողոսացիս,Կող"},
    {"1TH", "1Thess", u"1 Thessalonians,1 Thess,1 Thes,1 Th", u"1 Фессалоникийцам,1 Фес,1 Фесс,1 Солунянам,1 Сол", u"1 Թեսաղոնիկեցիներին,1 Թեսաղոնիկեցիս,1 Թես"},
    {"2TH", "2Thess", u"2 Thessalonians,2 Thess,2 Thes,2 Th", u"2 Фессалоникийцам,2 Фес,2 Фесс,2 Солунянам,2 Сол", u"2 Թեսաղոնիկեցիներին,2 Թեսաղոնիկեցիս,2 Թես"},
    {"1TI", "1Tim", u"1 Timothy,1 Tim,1 Ti", u"1 Тимофею,1 Тим,1 Тм", u"1 Տիմոթեոսին,1 Տիմոթեոս,1 Տիմ"},
    {"2TI", "2Tim", u"2 Timothy,2 Tim,2 Ti", u"2 Тимофею,2 Тим,2 Тм", u"2 Տիմոթեոսին,2 Տիմոթեոս,2 Տիմ"},
    {"TIT", "Titus", u"Titus,Tit", u"Титу,Тит", u"Տիտոսին,Տիտոս"},
    {"PHM", "Phlm", u"Philemon,Phlm,Phm,Philem", u"Филимону,Флм,Филим,Фм", u"Փիլիմոնին,Փիլիմոն"},
    {"HEB", "Heb", u"Hebrews,Heb", u"Евреям,Евр", u"Եբրայեցիներին,Եբրայեցիս,Եբր"},
    {"JAS", "Jas", u"James,Jas,Jam,Jm", u"Иакова,Иак,Иаков,Якова", u"Հակոբոս,Հակոբոսի,Հակ"},
    {"1PE", "1Pet", u"1 Peter,1 Pet,1 Pt,1 Pe", u"1 Петра,1 Пет,1 Петр,1 Пт", u"1 Պետրոս,1 Պետրոսի,1 Պետ"},
    {"2PE", "2Pet", u"2 Peter,2 Pet,2 Pt,2 Pe", u"2 Петра,2 Пет,2 Петр,2 Пт", u"2 Պետրոս,2 Պետրոսի,2 Պետ"},
    {"1JN", "1John", u"1 John,1 Jn,1 Jhn,1 Joh", u"1 Иоанна,1 Ин,1 Иоан,1 Ио", u"1 Հովհաննես,1 Հովհաննեսի,1 Հովհ,1 Հով"},
    {"2JN", "2John", u"2 John,2 Jn,2 Jhn,2 Joh", u"2 Иоанна,2 Ин,2 Иоан,2 Ио", u"2 Հովհաննես,2 Հովհաննեսի,2 Հովհ,2 Հով"},
    {"3JN", "3John", u"3 John,3 Jn,3 Jhn,3 Joh", u"3 Иоанна,3 Ин,3 Иоан,3 Ио", u"3 Հովհաննես,3 Հովհաննեսի,3 Հովհ,3 Հով"},
    {"JUD", "Jude", u"Jude,Jud", u"Иуды,Иуд,Иуда", u"Հուդա,Հուդայի,Հուդ"},
    {"REV", "Rev", u"Revelation,Rev,Re,Rv,Revelations,Apocalypse", u"Откровение,Откр,От,Апок,Апокалипсис", u"Հայտնություն,Հայտնության,Հայտ"},
    // Books that only some Bibles have.
    {"TOB", "Tob", u"Tobit,Tob,Tb", u"Товит,Тов,Товита", u"Տոբիթ,Տովբիթ"},
    {"JDT", "Jdt", u"Judith,Jdt,Jdth", u"Иудифь,Иудиф,Юдифь", u"Հուդիթ"},
    {"ESG", "EsthGr", u"Greek Esther,Esther (Greek),EsthGr", u"", u""},
    {"WIS", "Wis", u"Wisdom,Wis,Ws,Wisdom of Solomon", u"Премудрость Соломона,Прем,Премудрость", u"Իմաստություն Սողոմոնի,Իմաստություն"},
    {"SIR", "Sir", u"Sirach,Sir,Ecclesiasticus,Ecclus", u"Сирах,Сир,Премудрость Иисуса Сына Сирахова,Сираха", u"Սիրաք"},
    {"BAR", "Bar", u"Baruch,Bar", u"Варух,Вар,Варуха", u"Բարուք"},
    {"LJE", "EpJer", u"Letter of Jeremiah,Epistle of Jeremiah,Let Jer", u"Послание Иеремии,Посл Иер", u""},
    {"S3Y", "PrAzar", u"Song of the Three Young Men,Prayer of Azariah", u"", u""},
    {"SUS", "Sus", u"Susanna,Sus", u"", u""},
    {"BEL", "Bel", u"Bel and the Dragon,Bel", u"", u""},
    {"1MA", "1Macc", u"1 Maccabees,1 Macc,1 Mac", u"1 Маккавейская,1 Мак,1 Макк", u"1 Մակաբայեցիներ,1 Մակաբայեցվոց,1 Մակ"},
    {"2MA", "2Macc", u"2 Maccabees,2 Macc,2 Mac", u"2 Маккавейская,2 Мак,2 Макк", u"2 Մակաբայեցիներ,2 Մակաբայեցվոց,2 Մակ"},
    {"3MA", "3Macc", u"3 Maccabees,3 Macc,3 Mac", u"3 Маккавейская,3 Мак,3 Макк", u"3 Մակաբայեցիներ,3 Մակ"},
    {"4MA", "4Macc", u"4 Maccabees,4 Macc,4 Mac", u"4 Маккавейская,4 Мак", u""},
    {"1ES", "1Esd", u"1 Esdras,1 Esd", u"2 Ездры,2 Езд", u"2 Եզրաս"},
    {"2ES", "2Esd", u"2 Esdras,2 Esd", u"3 Ездры,3 Езд", u"3 Եզրաս"},
    {"MAN", "PrMan", u"Prayer of Manasseh,Pr Man", u"Молитва Манассии", u""},
    {"PS2", "AddPs", u"Psalm 151,Additional Psalm", u"", u""},
};
QRegularExpression re(const QString &p) { return QRegularExpression(p, QRegularExpression::UseUnicodePropertiesOption); }
bool isArmenianWord(const QString &w) { return std::any_of(w.begin(), w.end(), armenian::isLetter); }
}

const QList<BibleBook> &BibleBook::all()
{
    static const QList<BibleBook> list = [] {
        QList<BibleBook> out;
        auto split = [](const char16_t *s) { return QString::fromUtf16(s).split(u',', Qt::SkipEmptyParts); };
        for (const auto &r : rows) out.append({QString::fromLatin1(r.code), QString::fromLatin1(r.osis), split(r.english), split(r.russian), split(r.armenian)});
        return out;
    }();
    return list;
}
QString BibleBook::name(const QString &language) const
{
    const QString l = language.toLower();
    if (l.startsWith(u"ru") && !russian.isEmpty()) return russian[0];
    if ((l.startsWith(u"hy") || l.startsWith(u"arm")) && !armenian.isEmpty()) return armenian[0];
    return english[0];
}
const BibleBook *BibleBook::byCode(const QString &c)
{
    static const auto index = [] { QHash<QString, const BibleBook *> d; for (const auto &b : all()) d.insert(b.code, &b); return d; }();
    return index.value(c.toUpper());
}
const BibleBook *BibleBook::byOsis(const QString &c)
{
    static const auto index = [] { QHash<QString, const BibleBook *> d; for (const auto &b : all()) d.insert(b.osis.toLower(), &b); return d; }();
    return index.value(c.toLower());
}

// MARK: Names people type
QString BibleBook::key(const QString &s, bool keepsAll)
{
    static const QRegularExpression ending = re(u"^\\s*(\\d)\\s*[-‑]?\\s*(?:е|я|ая|ое|й|st|nd|rd|րդ|ին)(?=[\\s.])"_s), roman = re(u"^\\s*(iii|ii|i)(?=[\\s.])"_s), other = re(u"[^\\p{L}\\p{N}]+"_s);
    static const QHash<QString, QString> numbers{{u"первое"_s, u"1"_s}, {u"первая"_s, u"1"_s}, {u"второе"_s, u"2"_s}, {u"вторая"_s, u"2"_s}, {u"третье"_s, u"3"_s}, {u"третья"_s, u"3"_s}, {u"четвертая"_s, u"4"_s}, {u"first"_s, u"1"_s}, {u"second"_s, u"2"_s}, {u"third"_s, u"3"_s}, {u"առաջին"_s, u"1"_s}, {u"երկրորդ"_s, u"2"_s}, {u"երրորդ"_s, u"3"_s}};
    static const QSet<QString> filler{u"послание"_s, u"книга"_s, u"книги"_s, u"пророка"_s, u"от"_s, u"к"_s, u"ко"_s, u"евангелие"_s, u"апостола"_s, u"святого"_s, u"соборное"_s, u"the"_s, u"book"_s, u"gospel"_s, u"according"_s, u"to"_s, u"epistle"_s, u"letter"_s, u"of"_s, u"st"_s, u"saint"_s, u"ավետարան"_s, u"ըստ"_s, u"գիրք"_s, u"թուղթ"_s};
    QString t = s.toLower().replace(u'ё', u'е');
    t.replace(ending, u"\\1 "_s);
    if (const auto m = roman.match(t); m.hasMatch()) t = QString::number(m.capturedLength(1)) + u' ' + t.mid(m.capturedEnd());
    t.replace(other, u" "_s);
    QStringList words = t.split(u' ', Qt::SkipEmptyParts);
    if (words.size() > 1) if (const auto n = numbers.constFind(words[0]); n != numbers.constEnd()) words[0] = *n;
    QStringList plain = words;
    if (!keepsAll) plain.removeIf([&](const QString &w) { return filler.contains(w); });
    QString out;
    for (const auto &w : plain.isEmpty() ? words : plain) out += isArmenianWord(w) ? armenian::fold(w) : w;
    return out;
}
QString BibleBook::alias(const QString &typed)
{
    static const auto aliases = [] {
        QHash<QString, QString> d;
        for (const bool full : {true, false}) for (const auto &b : all()) for (const auto &n : QStringList{b.osis, b.code} + b.names()) if (const QString k = key(n, full); !d.contains(k)) d.insert(k, b.code);
        return d;
    }();
    const auto i = aliases.constFind(key(typed, true));
    return i != aliases.constEnd() ? *i : aliases.value(key(typed));
}
BibleBook::Meant BibleBook::find(const QString &typed, const QList<Name> &names)
{
    static const auto ordered = [] { QList<Name> l; for (const auto &b : all()) for (const auto &n : QStringList{b.osis} + b.names()) l.append({key(n), b.code}); return l; }();
    const QString k = key(typed);
    if (k.isEmpty()) return {};
    QList<Name> known;
    for (const auto &n : names) known.append({key(n.first), n.second});
    for (const auto &n : known) if (n.first == k) return {n.second, {n.second}};
    if (const QString c = alias(typed); !c.isEmpty()) return {c, {c}};
    known += ordered;
    QStringList out;
    for (const auto &[n, c] : known) if (n.startsWith(k) && !out.contains(c)) out.append(c);
    // Someone writes the name longer than we know it, for example with an ending.
    if (out.isEmpty() && k.size() >= 5) for (const auto &[n, c] : known) if (n.size() >= 4 && k.startsWith(n) && !out.contains(c)) out.append(c);
    return {out.size() == 1 ? out[0] : QString(), out};
}

// MARK: While typing
BookFinder::BookFinder(const Bible &b)
{
    isArmenian = !b.books.isEmpty() && lyrics::script(b.books[0].name) == lyrics::Script::Armenian;
    for (const auto &k : b.books) {
        Book x{k.code, {}};
        const auto *known = BibleBook::byCode(k.code);
        for (const auto &n : QStringList{k.name} + (known ? known->armenian + known->russian + known->english : QStringList())) if (const QString key = BibleBook::key(n); !key.isEmpty()) x.names.append({key, n});
        books.append(x);
    }
}
/// “1 Tagavorac” → “1tagavorac”, without the words around a name. Nothing if it is not Latin.
static std::optional<QByteArray> latinName(const QString &s)
{
    QList<std::optional<QByteArray>> words;
    qsizetype from = -1;
    for (qsizetype i = 0; i <= s.size(); ++i) {
        const bool isPart = i < s.size() && (s[i].isLetter() || s[i].isNumber() || QStringView(u"@'’`").contains(s[i]));
        if (isPart && from < 0) from = i;
        if (!isPart && from >= 0) { words.append(latin::typed(QStringView(s).mid(from, i - from))); from = -1; }
    }
    auto says = [](const std::optional<QByteArray> &w, const QStringList &one) { if (w) for (qsizetype i = 0; i < one.size(); ++i) if (latin::fit(*w, one[i]) == latin::Fit::Whole) return int(i); return -1; };
    static const QStringList ordinals{u"առաջին"_s, u"երկրորդ"_s, u"երրորդ"_s, u"չորրորդ"_s}, around{u"ավետարան"_s, u"ավետարանը"_s, u"ըստ"_s, u"գիրք"_s, u"թուղթ"_s};
    if (words.size() > 1) if (const int n = says(words[0], ordinals); n >= 0) words[0] = QByteArray::number(n + 1);
    int extra = 0;
    const auto first = std::find_if(s.begin(), s.end(), [](QChar c) { return !c.isSpace(); });
    if (first != s.end() && first->isNumber() && !words.isEmpty() && !words[0]) { words[0] = QByteArray(1, char(first->unicode() < 128 ? first->unicode() : 48)); extra = 1; }
    if (words.size() <= extra || std::any_of(words.begin(), words.end(), [](const auto &w) { return !w; })) return std::nullopt;
    auto names = words;
    if (words.size() > 1) names.removeIf([&](const auto &w) { return says(w, around) >= 0; });
    QByteArray out;
    for (const auto &w : names.isEmpty() ? words : names) out += *w;
    return out;
}
static QString fullName(const QString &code, const QString &like)
{
    if (const auto *b = BibleBook::byCode(code)) for (const auto &l : {b->armenian, b->russian, b->english}) if (l.contains(like)) return l[0];
    return like;
}
QList<BookFinder::Match> BookFinder::find(const QString &typed) const
{
    // An Armenian name in Latin letters counts as much as an English one if the text is Armenian.
    const auto latin = latinName(typed);
    if (const auto first = look(typed, isArmenian ? latin : std::nullopt); !first.isEmpty()) return first;
    if (!isArmenian && latin) if (const auto found = look({}, latin); !found.isEmpty()) return found;
    // Typed with the other keyboard layout switched on.
    const QString other = otherLayout(typed);
    if (other != typed) if (const auto found = look(other); !found.isEmpty()) return found;
    return latin && latin->size() > 1 ? look({}, latin, true) : QList<Match>();
}
QList<BookFinder::Match> BookFinder::look(const QString &typed, const std::optional<QByteArray> &latin, bool rare) const
{
    const QString k = BibleBook::key(typed), alias = BibleBook::alias(typed);
    if (k.isEmpty() && !latin) return {};
    const bool isNumbered = k.isEmpty() ? latin->at(0) >= '0' && latin->at(0) <= '9' : k[0].isNumber();
    struct Best { int rank = 9; QString name; QString code; };
    QList<Best> all;
    for (const auto &b : books) {
        Best out;
        for (qsizetype i = 0; i < b.names.size(); ++i) {
            const auto &[key, name] = b.names[i];
            qsizetype digits = 0;
            if (!isNumbered) while (digits < key.size() && key[digits].isNumber()) ++digits;
            const QString bare = key.mid(digits);
            int r = k.isEmpty() ? 9 : key == k ? 0 : key.startsWith(k) || bare.startsWith(k) ? 1 : k.size() > 2 && key.contains(k) ? 2 : k.size() > 4 && key.size() > 3 && k.startsWith(key) ? 3 : 9;
            if (latin && r > 0 && lyrics::script(key) == lyrics::Script::Armenian)
                switch (latin::fit(*latin, bare, rare)) { case latin::Fit::Whole: r = 0; break; case latin::Fit::Begins: r = qMin(r, 1); break; case latin::Fit::Opens: r = qMin(r, 2); break; case latin::Fit::None: break; }
            // The full name of the language that was typed says more than its abbreviation.
            if (r < out.rank) out = {r, i == 0 ? QString() : fullName(b.code, name), {}};
        }
        // Another name in the language of this Bible says nothing new.
        if (!b.names.isEmpty() && lyrics::script(out.name) == lyrics::script(b.names[0].second)) out.name.clear();
        if (!k.isEmpty() && b.code == alias) out.rank = 0;
        out.code = b.code;
        if (out.rank < 9) all.append(out);
    }
    int top = 9;
    for (const auto &x : all) top = qMin(top, x.rank);
    all.removeIf([&](const Best &x) { return top < 2 ? x.rank >= 2 : x.rank != top; });
    std::stable_sort(all.begin(), all.end(), [](const Best &a, const Best &b) { return a.rank < b.rank; });
    QList<Match> out;
    for (const auto &x : all) out.append({x.code, x.name});
    return out;
}
QString BookFinder::otherLayout(const QString &s)
{
    static const auto map = [] {
        const QString a = u"qwertyuiop[]asdfghjkl;'zxcvbnm,.`"_s, b = u"йцукенгшщзхъфывапролджэячсмитьбюё"_s;
        QHash<QChar, QChar> d;
        for (qsizetype i = 0; i < a.size(); ++i) { d.insert(a[i], b[i]); d.insert(b[i], a[i]); }
        return d;
    }();
    QString out = s.toLower();
    for (QChar &c : out) c = map.value(c, c);
    return out;
}
std::pair<QString, QString> BookFinder::split(const QString &s)
{
    static const QRegularExpression shape = re(u"^(\\s*[1-4]?[^\\d]*\\p{L}[^\\d]*?)[\\s.,:]*(\\d[\\d\\s:.,–—−‑\\-]*)?$"_s);
    const auto m = shape.match(s);
    return m.hasMatch() ? std::pair{m.captured(1), m.captured(2)} : std::pair{s, QString()};
}

} // namespace amvon
