import Foundation
import Testing
@testable import Interchange

/// Armenian typed with Latin letters, the way different people do it.
@Suite struct LatinLetters {
    private static let armenian = Bible(name: "Names", abbreviation: "N", language: "hy", books: BibleBook.all.prefix(66).map { .init(code: $0.code, name: $0.armenian[$0.code == "DEU" ? 2 : 0], chapters: [[.init(1, "ա")]]) })
    private static let finder = BookFinder(armenian)

    @Test(arguments: [
        ("PSA", "saxmos saghmos Saxmos SAGHMOS sakhmos saxm sagm saxmosner sax"), ("GEN", "cnndoc tsnndots cnndots tsnndoc cndoc tsnendots cnn"), ("EXO", "elq yelq elk yelk"), ("LEV", "ghevtakan xevtakan ghevtacis xevtacis levtacis"),
        ("JOS", "hesu hesou"), ("JDG", "datavorner datavorac datavorats dat"), ("RUT", "hrut hrout hrrut"), ("1SA", "1tagavorac 1 t'agavorac 1thagavorats"), ("1KI", "3tagavorac 3tag"), ("2CH", "2mnacordac 2mnatsordats 2mnac"),
        ("EZR", "ezras yezras"), ("NEH", "neemia neyemia"), ("EST", "ester yester esther"), ("JOB", "hob"), ("PRO", "arakner aracner arakac arrakats"), ("ECC", "joxovox zhoxovox zhoghovogh joghovogh"),
        ("SNG", "erg yerg ergergoc yergyergots"), ("ISA", "esayi yesayi esai yesai"), ("JER", "eremia yeremia yeremya"), ("LAM", "oghb voghb voxb oxb"), ("EZK", "ezekiel yezekiel"), ("DAN", "daniel daniyel"), ("HOS", "osee ovsee"),
        ("JOL", "hovel"), ("AMO", "amos amovs"), ("OBA", "abdia abdya"), ("JON", "hovnan"), ("MIC", "miqia mikia miqya"), ("NAM", "naum"), ("HAB", "ambakum ambakoum"), ("ZEP", "sofonia soponia sophonia"), ("HAG", "ange"),
        ("ZEC", "zaqaria zakaria"), ("MAL", "maghaqia maxakia malakia"), ("MAT", "matteos mateos mattheos matevos mat"), ("MRK", "markos mar"), ("LUK", "ghukas xukas ghoukas lukas gukas"), ("JHN", "hovhannes hovhanes hov"),
        ("ACT", "gorcq gortsq gortsk gorck gorts"), ("ROM", "hromeaciner hromeatsis hromeacis hrom"), ("1CO", "1kornt 1korntacis 1kornthatsis 1kor"), ("GAL", "gaghatacis gaxatacis galatacis"), ("EPH", "epesacis efesatsis yepesacis"),
        ("PHP", "pilippecis filippecis filipecis philippetsis"), ("COL", "koghosacis kolosacis koxosacis"), ("1TH", "1tesaghonikecis 1tesaxon"), ("2TI", "2timoteos 2timot'eos"), ("TIT", "titos"), ("PHM", "filimon pilimon"),
        ("HEB", "ebrayecis yebrayecis yebrayetsis ebraecis"), ("JAS", "hakobos hagopos"), ("2PE", "2petros 2bedros 2pet"), ("3JN", "3hovhannes 3hov"), ("JUD", "huda houda"), ("REV", "haytnutyun haytnutiun hajtnutjun haytnut hayt")
    ])
    func books(_ code: String, _ typed: String) { for t in typed.split(separator: " ") { #expect(Self.finder.find(String(t)).first?.code == code, "\(t): \(Self.finder.find(String(t)).map(\.code))") } }

    @Test func namesAsTheyAreTyped() {
        // From the second letter on the book is there, among others at first.
        for (name, code) in [("saghmos", "PSA"), ("ghukas", "LUK"), ("tsnndots", "GEN"), ("hovhannes", "JHN"), ("gortsq", "ACT"), ("khndr", nil), ("haytnutyun", "REV")] as [(String, String?)] {
            for n in 2...name.count { let t = String(name.prefix(n)); if let code { #expect(Self.finder.find(t).contains { $0.code == code }, "\(t)") } }
        }
        #expect(Self.finder.find("saxmos").first?.said == nil); #expect(Self.finder.find("1 tagavorac").map(\.code) == ["1SA"]); #expect(Self.finder.find("tagavorac").map(\.code) == ["1SA", "2SA", "1KI", "2KI"])
        #expect(Self.finder.find("erkrord petros").first?.code == "2PE"); #expect(Self.finder.find("Matteosi avetaran").first?.code == "MAT"); #expect(Self.finder.find("yerg yergoc").first?.code == "SNG")
        for t in ["river", "xyz", "hello"] { #expect(Self.finder.find(t).isEmpty, "\(t): \(Self.finder.find(t).map(\.code))") }
    }
    @Test func otherLanguagesStay() {
        for b in BibleBook.all.prefix(66) { for n in b.english + b.russian + b.armenian { #expect(Self.finder.find(n).first?.code == b.code, "\(n): \(Self.finder.find(n).map(\.code))") } }
        // In a Russian text, Armenian in Latin letters is only tried when the name means nothing else.
        let ru = BookFinder(Bible(name: "R", abbreviation: "R", language: "ru", books: BibleBook.all.prefix(66).map { .init(code: $0.code, name: $0.russian[0], chapters: [[.init(1, "а")]]) }))
        #expect(ru.find("ha").map(\.code) == ["HAB", "HAG"]); #expect(ru.find("saxmos").map(\.code) == ["PSA"]); #expect(ru.find("saxmos").first?.said == "Սաղմոս"); #expect(ru.find("gc").first?.code == "PSA"); #expect(ru.find("by").first?.code == "JHN")
    }

    private static let words = ["Աստված", "Աստուած", "Հիսուս", "Յիսուս", "սեր", "խոսք", "խօսք", "հոգի", "ճշմարտություն", "լույս", "լոյս", "մեծ", "ոչ", "եւ", "կյանք", "ջուր", "շնորհք", "ընկեր", "հայր", "այս", "սենեակ", "ձեր", "փրկիչ", "երկիր", "ուրախ", "հաւատք", "ծառայ", "որդի"]
    private static let search = BibleSearch(Bible(name: "W", abbreviation: "W", language: "hy", books: [.init(code: "GEN", name: "Ծննդոց", chapters: [words.enumerated().map { .init($0.offset + 1, "այնտեղ «\($0.element)», մոտ") }])]))
    @Test(arguments: [("astvac astvats asdvadz astv", [1, 2]), ("hisus hisous jisus", [3, 4]), ("ser", [5]), ("xosq khosk xosk", [6, 7]), ("hogi", [8]), ("chshmartutyun chishmartutyun jshmartutyun", [9]), ("luys louys loys lujs", [10, 11]), ("mec mets", [12]), ("voch", [13]), ("ev yev", [14]),
                      ("kyanq kyank kjanq", [15]), ("jur djur", [16]), ("shnorhq shnork", [17]), ("ynker enker @nker nker", [18]), ("hayr hajr", [19]), ("ays", [20]), ("senyak", [21]), ("dzer", [22]), ("prkich phrkich frkich", [23]), ("erkir yerkir", [24]), ("urax ourakh urakh", [25]), ("havatq hawatk", [26]), ("carra tsara", [27]), ("vordi ordi", [28])])
    func inTheText(_ typed: String, _ verses: [Int]) {
        for t in typed.split(separator: " ") {
            #expect(Self.search.search(String(t)).hits.map(\.address.verse) == verses, "\(t)")
            #expect(verses.allSatisfy { v in BibleSearch.marks("այնտեղ «\(Self.words[v - 1])», մոտ", String(t)).map(\.found) == [false, true, false] }, "\(t)")
        }
    }
    @Test func severalWords() {
        let s = Self.search
        #expect(s.search("aynteghser mot").total == 0); #expect(s.search("ayntegh ser").hits.map(\.address.verse) == [5]); #expect(s.search("սեր mot").hits.map(\.address.verse) == [5]); #expect(s.search("ser, mot").total == 1)
        #expect(s.search("\"ayntex ser\"").total == 1); #expect(s.search("\"ser ayntex\"").total == 0); #expect(s.search("\"aynte ser\"").total == 0); #expect(s.search("ayntex", in: "GEN").total == Self.words.count); #expect(s.search("ayntex", in: "EXO").total == 0)
        #expect(s.search("ayntex", limit: 3).hits.count == 3); #expect(s.search("qwrtplk").total == 0); #expect(s.search("hogi 5").total == 0)
    }
    @Test func whatIsLatin() {
        #expect(ArmenianLatin.typed("Šnorh") == Array("shnorh".utf8)); #expect(ArmenianLatin.typed("t'agavor") == Array("tagavor".utf8)); #expect(ArmenianLatin.typed("սեր") == nil && ArmenianLatin.typed("любовь") == nil && ArmenianLatin.typed("12") == nil)
        #expect(ArmenianLatin.fit(Array("sag".utf8), "սաղմոս") == .opens); #expect(ArmenianLatin.fit(Array("saxmos".utf8), "սաղմոս") == .whole); #expect(ArmenianLatin.fit(Array("saxm".utf8), "սաղմոս") == .begins); #expect(ArmenianLatin.fit(Array("saxmosik".utf8), "սաղմոս") == .none)
    }
}
