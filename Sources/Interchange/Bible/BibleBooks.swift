import Foundation

/// The books of the Bible: identifiers used by the file formats, and names people type.
public struct BibleBook: Sendable {
    public let code: String, osis: String, english: [String], russian: [String], armenian: [String]
    /// The first name of each language is the full one.
    init(_ code: String, _ osis: String, _ english: String, _ russian: String, _ armenian: String = "") {
        func split(_ s: String) -> [String] { s.components(separatedBy: ",").filter { !$0.isEmpty } }
        self.code = code; self.osis = osis; self.english = split(english); self.russian = split(russian); self.armenian = split(armenian)
    }
    public func name(language: String) -> String {
        let l = language.lowercased()
        if l.hasPrefix("ru"), let n = russian.first { return n }
        if l.hasPrefix("hy") || l.hasPrefix("arm"), let n = armenian.first { return n }
        return english[0]
    }

    /// The first 66 in the order most formats number them.
    public static let all: [BibleBook] = [
        .init("GEN", "Gen", "Genesis,Gen,Ge,Gn", "Бытие,Быт,Бт", "Ծննդոց,Ծն"), .init("EXO", "Exod", "Exodus,Exod,Ex,Exo", "Исход,Исх", "Ելք,Ելից"), .init("LEV", "Lev", "Leviticus,Lev,Lv", "Левит,Лев,Лв", "Ղևտական,Ղևտացիս,Ղևտացոց,Ղևտ"),
        .init("NUM", "Num", "Numbers,Num,Nm,Nu", "Числа,Чис,Числ,Чс", "Թվեր,Թվոց,Թիվք"), .init("DEU", "Deut", "Deuteronomy,Deut,Dt,De", "Второзаконие,Втор,Вт", "Երկրորդ Օրենք,Բ Օրենք,2 Օրինաց,Երկրորդումն Օրինաց"), .init("JOS", "Josh", "Joshua,Josh,Jos", "Иисус Навин,Нав,Иис Нав,ИсНав,Навин", "Հեսու,Յեսու"),
        .init("JDG", "Judg", "Judges,Judg,Jdg,Jg", "Судьи,Суд,Судей", "Դատավորներ,Դատավորաց,Դատ"), .init("RUT", "Ruth", "Ruth,Rth,Ru", "Руфь,Руф", "Հռութ"), .init("1SA", "1Sam", "1 Samuel,1 Sam,1 Sa,1 Sm", "1 Царств,1 Цар,1 Самуила", "1 Թագավորաց,1 Թագ,1 Սամուել"),
        .init("2SA", "2Sam", "2 Samuel,2 Sam,2 Sa,2 Sm", "2 Царств,2 Цар,2 Самуила", "2 Թագավորաց,2 Թագ,2 Սամուել"), .init("1KI", "1Kgs", "1 Kings,1 Kgs,1 Ki,1 Kin", "3 Царств,3 Цар", "3 Թագավորաց,3 Թագ"), .init("2KI", "2Kgs", "2 Kings,2 Kgs,2 Ki,2 Kin", "4 Царств,4 Цар", "4 Թագավորաց,4 Թագ"),
        .init("1CH", "1Chr", "1 Chronicles,1 Chron,1 Chr,1 Ch", "1 Паралипоменон,1 Пар,1 Хроник,1 Лет", "1 Մնացորդաց,1 Մնաց"), .init("2CH", "2Chr", "2 Chronicles,2 Chron,2 Chr,2 Ch", "2 Паралипоменон,2 Пар,2 Хроник,2 Лет", "2 Մնացորդաց,2 Մնաց"), .init("EZR", "Ezra", "Ezra,Ezr", "Ездра,Езд,1 Ездры,Ездры,1 Езд", "Եզրաս,Եզր,1 Եզրաս"),
        .init("NEH", "Neh", "Nehemiah,Neh,Ne", "Неемия,Неем,Неемии,Нм", "Նեեմիա,Նեեմ"), .init("EST", "Esth", "Esther,Esth,Est", "Есфирь,Есф,Эсфирь", "Եսթեր,Եսթ"), .init("JOB", "Job", "Job,Jb", "Иов,Иова", "Հոբ,Յոբ"),
        .init("PSA", "Ps", "Psalm,Psalms,Ps,Psa,Pss,Psalter", "Псалом,Псалтирь,Псалтырь,Пс,Псал,Псалмы,Псл", "Սաղմոս,Սաղմոսներ,Սաղմոսաց,Սաղմ,Սղ"), .init("PRO", "Prov", "Proverbs,Prov,Pro,Prv,Pr", "Притчи,Притч,Прит,Пр,Притчей", "Առակներ,Առակաց,Առակ"), .init("ECC", "Eccl", "Ecclesiastes,Eccl,Ecc,Eccles,Qoh", "Екклесиаст,Еккл,Екк,Ек,Екклезиаст,Экклезиаст", "Ժողովող,Ժող"),
        .init("SNG", "Song", "Song of Songs,Song of Solomon,Song,Sng,SoS,Canticles,Cant", "Песнь Песней,Песн,Песня Песней,Песни Песней,Песнь", "Երգ Երգոց,Երգ,Երգոց"), .init("ISA", "Isa", "Isaiah,Isa,Is", "Исаия,Ис,Исаии,Исаи,Исайя", "Եսայի,Եսայու,Ես"), .init("JER", "Jer", "Jeremiah,Jer,Je", "Иеремия,Иер,Иерем,Иеремии", "Երեմիա,Երեմիայի,Եր"),
        .init("LAM", "Lam", "Lamentations,Lam,La", "Плач Иеремии,Плач,Плч", "Ողբ Երեմիայի,Երեմիայի ողբերը,Ողբ"), .init("EZK", "Ezek", "Ezekiel,Ezek,Ezk,Eze", "Иезекииль,Иез,Иезекииля,Иезек", "Եզեկիել,Եզեկ,Եզկ"), .init("DAN", "Dan", "Daniel,Dan,Dn,Da", "Даниил,Дан,Даниила", "Դանիել,Դան"),
        .init("HOS", "Hos", "Hosea,Hos,Ho", "Осия,Ос,Осии", "Օսեե,Ովսեե,Ովսե,Օս"), .init("JOL", "Joel", "Joel,Jol,Jl", "Иоиль,Иоил,Иоиля", "Հովել,Յովել"), .init("AMO", "Amos", "Amos,Amo,Am", "Амос,Ам,Амоса", "Ամոս,Ամովս"),
        .init("OBA", "Obad", "Obadiah,Obad,Oba,Ob", "Авдий,Авд,Авдия", "Աբդիա,Աբդիու"), .init("JON", "Jonah", "Jonah,Jon,Jnh", "Иона,Ион,Ионы", "Հովնան,Յովնան"), .init("MIC", "Mic", "Micah,Mic,Mi", "Михей,Мих,Михея", "Միքիա,Միք"),
        .init("NAM", "Nah", "Nahum,Nah,Nam,Na", "Наум,Наума", "Նաում"), .init("HAB", "Hab", "Habakkuk,Hab,Hb", "Аввакум,Авв,Аввакума", "Ամբակում,Ամբ"), .init("ZEP", "Zeph", "Zephaniah,Zeph,Zep,Zp", "Софония,Соф,Софонии", "Սոփոնիա,Սոփ"),
        .init("HAG", "Hag", "Haggai,Hag,Hg", "Аггей,Агг,Аггея", "Անգե"), .init("ZEC", "Zech", "Zechariah,Zech,Zec,Zc", "Захария,Зах,Захарии", "Զաքարիա,Զաք"), .init("MAL", "Mal", "Malachi,Mal,Ml", "Малахия,Мал,Малахии", "Մաղաքիա,Մաղ"),
        .init("MAT", "Matt", "Matthew,Matt,Mat,Mt", "Матфея,Мф,Мат,Матф,Матфей,Мт,Матвея,Матвей", "Մատթեոս,Մաթևոս,Մատթեոսի,Մաթևոսի,Մատ,Մտ"), .init("MRK", "Mark", "Mark,Mrk,Mk,Mar", "Марка,Мк,Мар,Марк,Мр", "Մարկոս,Մարկոսի,Մրկ,Մկ"), .init("LUK", "Luke", "Luke,Luk,Lk,Lu", "Луки,Лк,Лук,Лука", "Ղուկաս,Ղուկասի,Ղուկ,Ղկ"),
        .init("JHN", "John", "John,Jhn,Jn,Joh", "Иоанна,Ин,Иоан,Иоанн,Ио,Иоа", "Հովհաննես,Հովհաննեսի,Հովհ,Յովհաննէս,Հհ,Հով"), .init("ACT", "Acts", "Acts,Act,Acts of the Apostles,Ac", "Деяния,Деян,Деяния Апостолов,Деяния святых Апостолов,Дн", "Գործք Առաքելոց,Գործք,Գործք առաքելոց,Գործ"), .init("ROM", "Rom", "Romans,Rom,Ro,Rm", "Римлянам,Рим,Рм", "Հռոմեացիներին,Հռոմեացիս,Հռոմ,Հռ"),
        .init("1CO", "1Cor", "1 Corinthians,1 Cor,1 Co", "1 Коринфянам,1 Кор,1 Коринф", "1 Կորնթացիներին,1 Կորնթացիս,1 Կորնթ,1 Կոր"), .init("2CO", "2Cor", "2 Corinthians,2 Cor,2 Co", "2 Коринфянам,2 Кор,2 Коринф", "2 Կորնթացիներին,2 Կորնթացիս,2 Կորնթ,2 Կոր"), .init("GAL", "Gal", "Galatians,Gal,Ga", "Галатам,Гал,Гл", "Գաղատացիներին,Գաղատացիս,Գաղ"),
        .init("EPH", "Eph", "Ephesians,Eph,Ephes", "Ефесянам,Еф,Ефес,Эф,Эфесянам", "Եփեսացիներին,Եփեսացիս,Եփես,Եփ"), .init("PHP", "Phil", "Philippians,Phil,Php,Pp", "Филиппийцам,Флп,Фил,Филип,Филипп,Фп", "Փիլիպպեցիներին,Փիլիպպեցիս,Փիլիպ"), .init("COL", "Col", "Colossians,Col", "Колоссянам,Кол,Колос,Колосянам", "Կողոսացիներին,Կողոսացիս,Կող"),
        .init("1TH", "1Thess", "1 Thessalonians,1 Thess,1 Thes,1 Th", "1 Фессалоникийцам,1 Фес,1 Фесс,1 Солунянам,1 Сол", "1 Թեսաղոնիկեցիներին,1 Թեսաղոնիկեցիս,1 Թես"), .init("2TH", "2Thess", "2 Thessalonians,2 Thess,2 Thes,2 Th", "2 Фессалоникийцам,2 Фес,2 Фесс,2 Солунянам,2 Сол", "2 Թեսաղոնիկեցիներին,2 Թեսաղոնիկեցիս,2 Թես"), .init("1TI", "1Tim", "1 Timothy,1 Tim,1 Ti", "1 Тимофею,1 Тим,1 Тм", "1 Տիմոթեոսին,1 Տիմոթեոս,1 Տիմ"),
        .init("2TI", "2Tim", "2 Timothy,2 Tim,2 Ti", "2 Тимофею,2 Тим,2 Тм", "2 Տիմոթեոսին,2 Տիմոթեոս,2 Տիմ"), .init("TIT", "Titus", "Titus,Tit", "Титу,Тит", "Տիտոսին,Տիտոս"), .init("PHM", "Phlm", "Philemon,Phlm,Phm,Philem", "Филимону,Флм,Филим,Фм", "Փիլիմոնին,Փիլիմոն"),
        .init("HEB", "Heb", "Hebrews,Heb", "Евреям,Евр", "Եբրայեցիներին,Եբրայեցիս,Եբր"), .init("JAS", "Jas", "James,Jas,Jam,Jm", "Иакова,Иак,Иаков,Якова", "Հակոբոս,Հակոբոսի,Հակ"), .init("1PE", "1Pet", "1 Peter,1 Pet,1 Pt,1 Pe", "1 Петра,1 Пет,1 Петр,1 Пт", "1 Պետրոս,1 Պետրոսի,1 Պետ"),
        .init("2PE", "2Pet", "2 Peter,2 Pet,2 Pt,2 Pe", "2 Петра,2 Пет,2 Петр,2 Пт", "2 Պետրոս,2 Պետրոսի,2 Պետ"), .init("1JN", "1John", "1 John,1 Jn,1 Jhn,1 Joh", "1 Иоанна,1 Ин,1 Иоан,1 Ио", "1 Հովհաննես,1 Հովհաննեսի,1 Հովհ,1 Հով"), .init("2JN", "2John", "2 John,2 Jn,2 Jhn,2 Joh", "2 Иоанна,2 Ин,2 Иоан,2 Ио", "2 Հովհաննես,2 Հովհաննեսի,2 Հովհ,2 Հով"),
        .init("3JN", "3John", "3 John,3 Jn,3 Jhn,3 Joh", "3 Иоанна,3 Ин,3 Иоан,3 Ио", "3 Հովհաննես,3 Հովհաննեսի,3 Հովհ,3 Հով"), .init("JUD", "Jude", "Jude,Jud", "Иуды,Иуд,Иуда", "Հուդա,Հուդայի,Հուդ"), .init("REV", "Rev", "Revelation,Rev,Re,Rv,Revelations,Apocalypse", "Откровение,Откр,От,Апок,Апокалипсис", "Հայտնություն,Հայտնության,Հայտ"),
        // Books that only some Bibles have.
        .init("TOB", "Tob", "Tobit,Tob,Tb", "Товит,Тов,Товита", "Տոբիթ,Տովբիթ"), .init("JDT", "Jdt", "Judith,Jdt,Jdth", "Иудифь,Иудиф,Юдифь", "Հուդիթ"), .init("ESG", "EsthGr", "Greek Esther,Esther (Greek),EsthGr", ""), .init("WIS", "Wis", "Wisdom,Wis,Ws,Wisdom of Solomon", "Премудрость Соломона,Прем,Премудрость", "Իմաստություն Սողոմոնի,Իմաստություն"),
        .init("SIR", "Sir", "Sirach,Sir,Ecclesiasticus,Ecclus", "Сирах,Сир,Премудрость Иисуса Сына Сирахова,Сираха", "Սիրաք"), .init("BAR", "Bar", "Baruch,Bar", "Варух,Вар,Варуха", "Բարուք"), .init("LJE", "EpJer", "Letter of Jeremiah,Epistle of Jeremiah,Let Jer", "Послание Иеремии,Посл Иер"), .init("S3Y", "PrAzar", "Song of the Three Young Men,Prayer of Azariah", ""),
        .init("SUS", "Sus", "Susanna,Sus", ""), .init("BEL", "Bel", "Bel and the Dragon,Bel", ""), .init("1MA", "1Macc", "1 Maccabees,1 Macc,1 Mac", "1 Маккавейская,1 Мак,1 Макк", "1 Մակաբայեցիներ,1 Մակաբայեցվոց,1 Մակ"), .init("2MA", "2Macc", "2 Maccabees,2 Macc,2 Mac", "2 Маккавейская,2 Мак,2 Макк", "2 Մակաբայեցիներ,2 Մակաբայեցվոց,2 Մակ"),
        .init("3MA", "3Macc", "3 Maccabees,3 Macc,3 Mac", "3 Маккавейская,3 Мак,3 Макк", "3 Մակաբայեցիներ,3 Մակ"), .init("4MA", "4Macc", "4 Maccabees,4 Macc,4 Mac", "4 Маккавейская,4 Мак"), .init("1ES", "1Esd", "1 Esdras,1 Esd", "2 Ездры,2 Езд", "2 Եզրաս"), .init("2ES", "2Esd", "2 Esdras,2 Esd", "3 Ездры,3 Езд", "3 Եզրաս"),
        .init("MAN", "PrMan", "Prayer of Manasseh,Pr Man", "Молитва Манассии"), .init("PS2", "AddPs", "Psalm 151,Additional Psalm", "")
    ]
    private static let byCode = Dictionary(uniqueKeysWithValues: all.map { ($0.code, $0) }), byOSIS = Dictionary(uniqueKeysWithValues: all.map { ($0.osis.lowercased(), $0) })
    public static func code(_ c: String) -> BibleBook? { byCode[c.uppercased()] }
    static func osis(_ c: String) -> BibleBook? { byOSIS[c.lowercased()] }
    /// Books numbered 1 to 66.
    static func number(_ n: Int) -> BibleBook? { (1...66).contains(n) ? all[n - 1] : nil }

    // MARK: Names people type
    /// Letters and digits only, without the words around a name: “Первое послание к Коринфянам” → “1коринфянам”.
    static func key(_ s: String, keepsAll: Bool = false) -> String {
        var t = s.lowercased().replacingOccurrences(of: "ё", with: "е")
        t = t.replacingOccurrences(of: "^\\s*(\\d)\\s*[-‑]?\\s*(?:е|я|ая|ое|й|st|nd|rd|րդ|ին)(?=[\\s.])", with: "$1 ", options: .regularExpression)
        t = t.replacingOccurrences(of: "^\\s*(iii|ii|i)(?=[\\s.])", with: "<$1>", options: .regularExpression)
        for (a, b) in [("<iii>", "3 "), ("<ii>", "2 "), ("<i>", "1 ")] { t = t.replacingOccurrences(of: a, with: b) }
        t = t.replacingOccurrences(of: "[^\\p{L}\\p{N}]+", with: " ", options: .regularExpression)
        let numbers = ["первое": "1", "первая": "1", "второе": "2", "вторая": "2", "третье": "3", "третья": "3", "четвертая": "4", "first": "1", "second": "2", "third": "3", "առաջին": "1", "երկրորդ": "2", "երրորդ": "3"]
        let filler: Set<String> = ["послание", "книга", "книги", "пророка", "от", "к", "ко", "евангелие", "апостола", "святого", "соборное", "the", "book", "gospel", "according", "to", "epistle", "letter", "of", "st", "saint", "ավետարան", "ըստ", "գիրք", "թուղթ"]
        var words = t.split(separator: " ").map(String.init)
        if words.count > 1, let n = numbers[words[0]] { words[0] = n }
        let plain = keepsAll ? words : words.filter { !filler.contains($0) }
        return (plain.isEmpty ? words : plain).map { $0.unicodeScalars.contains(where: ArmenianSpelling.isArmenian) ? ArmenianSpelling.fold($0) : $0 }.joined()
    }
    private static let aliases: [String: String] = {
        var d: [String: String] = [:]
        for full in [true, false] { for b in all { for n in [b.osis, b.code] + b.english + b.russian + b.armenian { let k = key(n, keepsAll: full); if d[k] == nil { d[k] = b.code } } } }
        return d
    }()
    /// The book with exactly this name or abbreviation.
    static func alias(_ typed: String) -> String? { aliases[key(typed, keepsAll: true)] ?? aliases[key(typed)] }
    private static let ordered: [(key: String, code: String)] = all.flatMap { b in ([b.osis] + b.english + b.russian + b.armenian).map { (key($0), b.code) } }

    /// The book meant by a typed name. A beginning is enough if it fits one book only; otherwise the candidates are returned.
    static func find(_ typed: String, names: [(name: String, code: String)] = []) -> (code: String?, candidates: [String]) {
        let k = key(typed)
        guard !k.isEmpty else { return (nil, []) }
        let own = names.map { (key($0.name), $0.code) }
        if let c = own.first(where: { $0.0 == k })?.1 ?? aliases[key(typed, keepsAll: true)] ?? aliases[k] { return (c, [c]) }
        var out: [String] = []
        for (n, c) in own + ordered where n.hasPrefix(k) && !out.contains(c) { out.append(c) }
        // Someone writes the name longer than we know it, for example with an ending.
        if out.isEmpty, k.count >= 5 { for (n, c) in own + ordered where n.count >= 4 && k.hasPrefix(n) && !out.contains(c) { out.append(c) } }
        return (out.count == 1 ? out[0] : nil, out)
    }
}

/// Finds the book someone is typing, in any of the languages we know and in the words of the open translation.
public struct BookFinder: Sendable {
    public struct Match: Equatable, Sendable, Identifiable {
        public var code: String
        /// The name that was meant, when the translation itself calls the book differently.
        public var said: String?
        public var id: String { code }
    }
    private struct Book: Sendable { var code: String, names: [(key: String, name: String)] }
    private let books: [Book], isArmenian: Bool
    public init(_ b: Bible) {
        isArmenian = b.books.first.map { LyricParser.script($0.name) == .armenian } ?? false
        books = b.books.map { k in
            let known = BibleBook.code(k.code).map { $0.armenian + $0.russian + $0.english } ?? []
            return Book(code: k.code, names: ([k.name] + known).map { (BibleBook.key($0), $0) }.filter { !$0.key.isEmpty })
        }
    }
    /// The likeliest first: an exact name or abbreviation, then every name that begins like this, in the order of the Bible.
    public func find(_ typed: String) -> [Match] {
        // An Armenian name in Latin letters counts as much as an English one if the text is Armenian.
        let latin = Self.latin(typed), first = look(typed, isArmenian ? latin : nil)
        guard first.isEmpty else { return first }
        if !isArmenian, let latin { let found = look("", latin); if !found.isEmpty { return found } }
        // Typed with the other keyboard layout switched on.
        let other = Self.otherLayout(typed), found = other == typed ? [] : look(other)
        return found.isEmpty && (latin?.count ?? 0) > 1 ? look("", latin, rare: true) : found
    }
    /// “1 Tagavorac” → “1tagavorac”, without the words around a name. Nil if it is not Latin.
    private static func latin(_ s: String) -> [UInt8]? {
        var words = s.split { !($0.isLetter || $0.isNumber || "@'’`".contains($0)) }.map(ArmenianLatin.typed), extra = 0
        func says(_ w: [UInt8]?, _ one: [String]) -> Int? { w.flatMap { w in one.firstIndex { ArmenianLatin.fit(w, $0) == .whole } } }
        if words.count > 1, let n = says(words[0], ["առաջին", "երկրորդ", "երրորդ", "չորրորդ"]) { words[0] = Array("\(n + 1)".utf8) }
        if let d = s.first(where: { !$0.isWhitespace }), d.isNumber, words.first == .some(nil) { words[0] = [d.asciiValue ?? 48]; extra = 1 }
        guard words.count > extra, !words.contains(where: { $0 == nil }) else { return nil }
        let names = words.count > 1 ? words.filter { says($0, ["ավետարան", "ավետարանը", "ըստ", "գիրք", "թուղթ"]) == nil } : words
        return (names.isEmpty ? words : names).compactMap { $0 }.flatMap { $0 }
    }
    private func look(_ typed: String, _ latin: [UInt8]? = nil, rare: Bool = false) -> [Match] {
        let k = BibleBook.key(typed), alias = BibleBook.alias(typed)
        guard !k.isEmpty || latin != nil else { return [] }
        let isNumbered = k.first?.isNumber ?? (48...57).contains(latin![0])
        func best(_ b: Book) -> (rank: Int, name: String)? {
            var out: (rank: Int, name: String)?
            for (i, n) in b.names.enumerated() {
                let bare = isNumbered ? n.key : String(n.key.drop { $0.isNumber })
                var r = k.isEmpty ? 9 : n.key == k ? 0 : n.key.hasPrefix(k) || bare.hasPrefix(k) ? 1 : k.count > 2 && n.key.contains(k) ? 2 : k.count > 4 && n.key.count > 3 && k.hasPrefix(n.key) ? 3 : 9
                if let latin, r > 0, LyricParser.script(n.key) == .armenian { switch ArmenianLatin.fit(latin, bare, rare: rare) { case .whole: r = 0; case .begins: r = min(r, 1); case .opens: r = min(r, 2); case .none: break } }
                // The full name of the language that was typed says more than its abbreviation.
                if r < 9, r < out?.rank ?? 9 { out = (r, i == 0 ? "" : Self.fullName(b.code, like: n.name)) }
            }
            // Another name in the language of this Bible says nothing new.
            if let n = out?.name, let own = b.names.first?.name, LyricParser.script(n) == LyricParser.script(own) { out?.name = "" }
            return !k.isEmpty && b.code == alias ? (0, out?.name ?? "") : out
        }
        let all = books.compactMap { b in best(b).map { (b.code, $0) } }, top = all.map(\.1.rank).min() ?? 9
        return all.filter { top < 2 ? $0.1.rank < 2 : $0.1.rank == top }.enumerated().sorted { ($0.element.1.rank, $0.offset) < ($1.element.1.rank, $1.offset) }.map { Match(code: $0.element.0, said: $0.element.1.name.isEmpty ? nil : $0.element.1.name) }
    }
    private static func fullName(_ code: String, like n: String) -> String {
        guard let b = BibleBook.code(code) else { return n }
        return [b.armenian, b.russian, b.english].first { $0.contains(n) }?.first ?? n
    }
    private static let layouts: [Character: Character] = {
        let a = Array("qwertyuiop[]asdfghjkl;'zxcvbnm,.`"), b = Array("йцукенгшщзхъфывапролджэячсмитьбюё"); var d: [Character: Character] = [:]
        for (x, y) in zip(a, b) { d[x] = y; d[y] = x }
        return d
    }()
    static func otherLayout(_ s: String) -> String { String(s.lowercased().map { layouts[$0] ?? $0 }) }
    /// “1 Cor 13 4-7” is the name of a book and the numbers after it.
    static func split(_ s: String) -> (name: String, numbers: String) {
        guard let m = s.firstMatch(of: #/^(\s*[1-4]?[^\d]*\p{L}[^\d]*?)[\s.,:]*(\d[\d\s:.,–—−‑\-]*)?$/#) else { return (s, "") }
        return (String(m.1), m.2.map(String.init) ?? "")
    }
}
