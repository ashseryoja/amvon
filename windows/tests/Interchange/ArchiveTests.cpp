#include "Interchange/Xml.h"
#include "Support.h"
#include <QProcess>
#include <QRandomGenerator>
#include <QStringConverter>

using namespace amvon;
using namespace amvon::tests;
using namespace Qt::StringLiterals;
using Kind = Failure::Kind;

/// Changes bytes of an archive in place, to imitate damage and attacks.
static QByteArray patched(QByteArray d, const QByteArray &find, const QByteArray &with) { if (find.size() != with.size()) qFatal("sizes differ"); return d.replace(find, with); }
/// Where the first record of the directory begins.
static qsizetype directory(const QByteArray &d) { return d.indexOf(QByteArray("PK\x01\x02", 4)); }
static QByteArray made(const Scratch &s, const Files &f) { return content(zipped(s, f, u"made.zip"_s)); }
static QByteArray wave(int n) { QByteArray d(n, Qt::Uninitialized); for (int i = 0; i < n; ++i) d[i] = char(i / 7); return d; }

class ArchiveTests : public QObject {
    Q_OBJECT
private slots:
    void whatIsWrittenIsReadBack()
    {
        const Scratch s;
        QByteArray noise(70000, Qt::Uninitialized);
        for (auto &c : noise) c = char(QRandomGenerator::global()->bounded(256));
        const QByteArray longOne = wave(3000000);
        const QString file = s.write(u"source.bin"_s, noise), path = s(u"a.zip"_s);
        {
            ZipWriter z(path);
            z.add("hello", u"Папка/Текст.txt"_s);
            z.add(longOne, u"long.bin"_s);
            z.addFile(file, u"Media/photo.jpg"_s);
            z.add({}, u"empty"_s);
            QVERIFY(!QFileInfo::exists(path)); // appears only when it is complete
            z.finish();
        }
        const ZipReader r(path);
        r.checkPaths();
        QStringList names;
        for (const auto &e : r.entries()) names.append(e.name);
        QCOMPARE(names, (QStringList{u"Папка/Текст.txt"_s, u"long.bin"_s, u"Media/photo.jpg"_s, u"empty"_s}));
        QCOMPARE(r.data(u"Папка/Текст.txt"_s), QByteArray("hello"));
        QCOMPARE(r.data(u"long.bin"_s), longOne);
        QVERIFY(r.data(u"empty"_s).isEmpty());
        QVERIFY(content(path).size() < 400000);
        r.extract(*r.entry(u"Media/photo.jpg"_s), s(u"out/photo.jpg"_s));
        QCOMPARE(content(s(u"out/photo.jpg"_s)), noise);
        QCOMPARE(failure([&] { r.data(u"nothing"_s); }), Failure(Kind::ArchiveMissing, u"nothing"_s));
    }
    void otherProgramsReadOurArchives()
    {
        const Scratch s;
        const QString path = zipped(s, {{u"one.txt"_s, "1"}, {u"dir/два.txt"_s, QByteArray(100000, 'A')}}, u"ours.zip"_s);
        // Both records of a file say that its name is in UTF-8.
        const auto d = content(path);
        for (const auto &[mark, flags] : {std::pair{"PK\x03\x04"_ba, 6}, std::pair{"PK\x01\x02"_ba, 8}}) for (auto i = d.indexOf(mark); i >= 0; i = d.indexOf(mark, i + 4)) QCOMPARE(d[i + flags + 1] & 0x08, 0x08);
#ifdef Q_OS_WIN
        // Windows itself: its tar.exe knows only the letters of one code page.
        const QString unpack = u"$ErrorActionPreference = 'Stop'; Add-Type -AssemblyName System.IO.Compression.FileSystem; [IO.Compression.ZipFile]::ExtractToDirectory('"_s + QDir::toNativeSeparators(path) + u"', '"_s + QDir::toNativeSeparators(s(u"out"_s)) + u"')"_s;
        QCOMPARE(QProcess::execute(u"C:/Windows/System32/WindowsPowerShell/v1.0/powershell.exe"_s, {u"-NoProfile"_s, u"-NonInteractive"_s, u"-Command"_s, unpack}), 0);
        QCOMPARE(content(s(u"out/one.txt"_s)), QByteArray("1"));
        QCOMPARE(content(s(u"out/dir/два.txt"_s)), QByteArray(100000, 'A'));
#else
        QProcess p;
        p.start(u"/usr/bin/unzip"_s, {u"-tq"_s, path});
        QVERIFY(p.waitForFinished());
        QCOMPARE(p.exitCode(), 0);
#endif
    }
    void archivesOfTheSystemAreRead()
    {
        const Scratch s;
        s.write(u"in/one.txt"_s, u"first"_s);
        s.write(u"in/sub/two.txt"_s, QByteArray("second ").repeated(5000));
        QProcess p;
        p.setWorkingDirectory(s(u"in"_s));
#ifdef Q_OS_WIN
        p.start(u"C:/Windows/System32/tar.exe"_s, {u"-a"_s, u"-cf"_s, s(u"x.zip"_s), u"one.txt"_s, u"sub"_s});
#else
        p.start(u"/usr/bin/zip"_s, {u"-qr"_s, s(u"x.zip"_s), u"."_s});
#endif
        QVERIFY(p.waitForFinished());
        const ZipReader r(s(u"x.zip"_s));
        QCOMPARE(r.data(u"sub/two.txt"_s).size(), 35000);
        QCOMPARE(r.data(u"one.txt"_s), QByteArray("first"));
    }
    void pathsThatLeaveTheFolderAreRefused_data()
    {
        QTest::addColumn<QString>("bad");
        for (const char *b : {"../../evil.txt", "/etc/evil1.txt", "a/../../ev.txt", "..\\..\\evil.txt", "C:\\win\\ev.txt"}) QTest::newRow(b) << QString::fromLatin1(b);
    }
    void pathsThatLeaveTheFolderAreRefused()
    {
        QFETCH(QString, bad);
        const Scratch s;
        const QByteArray good(bad.size(), 'a');
        const ZipReader r(patched(made(s, {{u"ok.txt"_s, "x"}, {QString::fromLatin1(good), "y"}}), good, bad.toLatin1()));
        QCOMPARE(failure([&] { r.checkPaths(); }), Failure(Kind::UnsafePath, bad));
    }
    void linksAreRefused()
    {
        const Scratch s;
        QByteArray d = made(s, {{u"link"_s, "/etc/passwd"}});
        const auto c = directory(d);
        d[c + 5] = 3; d[c + 40] = '\xFF'; d[c + 41] = '\xA1'; // made on Unix, mode of a symbolic link
        const ZipReader r(d);
        QVERIFY(r.entries()[0].isLink);
        QCOMPARE(failure([&] { r.checkPaths(); }), Failure(Kind::UnsafePath, u"link"_s));
    }
    void bombsAreRefused()
    {
        const Scratch s;
        const QByteArray real = made(s, {{u"zeros"_s, QByteArray(40 << 20, 0)}});
        QVERIFY(real.size() < 200000);
        QCOMPARE(failure([&] { ZipReader r(real); }), Failure(Kind::ArchiveTooLarge, u"zeros"_s));
        // The same file claiming to be small.
        QByteArray lie = real;
        lie.replace(directory(lie) + 24, 4, QByteArray("\0\x10\0\0", 4));
        const ZipReader r(lie);
        QCOMPARE(failure([&] { r.data(u"zeros"_s); }), Failure(Kind::ArchiveTooLarge, u"zeros"_s));
        QCOMPARE(failure([&] { r.extract(r.entries()[0], s(u"zeros"_s)); }), Failure(Kind::ArchiveTooLarge, u"zeros"_s));
        QCOMPARE(s.files(), QStringList{u"made.zip"_s}); // nothing left behind
        ZipReader::Limits few;
        few.entries = 2;
        const QByteArray many = made(s, {{u"0"_s, "x"}, {u"1"_s, "x"}, {u"2"_s, "x"}});
        QVERIFY(failure([&] { ZipReader x(many, few); }));
    }
    void damageIsNoticed()
    {
        const Scratch s;
        QByteArray text(20000, Qt::Uninitialized);
        for (int i = 0; i < text.size(); ++i) text[i] = char(i * 31 / 5);
        const QByteArray good = made(s, {{u"text"_s, text}});
        QCOMPARE(failure([&] { ZipReader r(QByteArray("not a zip")); })->kind, Kind::NotAnArchive);
        QCOMPARE(failure([&] { ZipReader r(QByteArray{}); })->kind, Kind::NotAnArchive);
        QVERIFY(failure([&] { ZipReader r(good.left(good.size() / 2)); }));
        QByteArray crc = good;
        crc[directory(crc) + 16] = char(crc[directory(crc) + 16] ^ 1);
        QCOMPARE(failure([&] { ZipReader(crc).data(u"text"_s); }), Failure(Kind::ArchiveDamaged, u"text"_s));
        QByteArray flip = good;
        for (int i = 200; i < 240; ++i) flip[i] = char(~flip[i]);
        QVERIFY(failure([&] { ZipReader(flip).data(u"text"_s); }));
        QByteArray locked = good;
        locked[directory(locked) + 8] = char(locked[directory(locked) + 8] | 1);
        QCOMPARE(failure([&] { ZipReader(locked).data(u"text"_s); }), Failure(Kind::Encrypted, u"text"_s));
    }
    /// Whatever the bytes are, the answer is an error, never a crash.
    void randomDamageNeverCrashes()
    {
        const Scratch s;
        const QByteArray good = made(s, {{u"a"_s, QByteArray(3000, 7)}, {u"b/c"_s, "hello"}});
        QRandomGenerator g(20261228);
        for (int n = 0; n < 1500; ++n) {
            QByteArray d = good;
            for (int k = g.bounded(1, 7); k > 0; --k) d[g.bounded(int(d.size()))] = char(g.bounded(256));
            if (g.bounded(2)) d.truncate(g.bounded(int(d.size()) + 1));
            failure([&] { const ZipReader r(d); for (const auto &e : r.entries()) failure([&] { r.data(e); }); });
        }
    }
    /// Files that need numbers of 64 bits, as programs write them that do not know the size beforehand.
    void sizesOf64BitsAreRead()
    {
        const Scratch s;
        QByteArray d = made(s, {{u"text"_s, "hello, hello"}});
        const auto c = directory(d);
        // Sizes and offset move from the record into an extra field behind the name.
        const QByteArray packed = d.mid(c + 20, 4), size = d.mid(c + 24, 4), offset = d.mid(c + 42, 4), zero(4, 0);
        const QByteArray extra = QByteArray("\x01\0\x18\0", 4) + size + zero + packed + zero + offset + zero;
        d.replace(c + 20, 8, QByteArray(8, '\xFF'));
        d.replace(c + 42, 4, QByteArray(4, '\xFF'));
        d[c + 30] = char(extra.size());
        d.insert(c + 46 + 4, extra);
        const auto e = d.lastIndexOf(QByteArray("PK\x05\x06", 4));
        d[e + 12] = char(d[e + 12] + extra.size());
        QCOMPARE(ZipReader(d).data(u"text"_s), QByteArray("hello, hello"));
    }
    /// Old programs of Windows and DOS write names in the page of their country.
    void namesOfOldProgramsAreRead()
    {
        const Scratch s;
        QByteArray d = made(s, {{u"aaaaa.txt"_s, "x"}});
        d.replace("aaaaa", QByteArray("\x8F\xA5\xE1\xAD\xEF")); // “Песня” in page 866
        QCOMPARE(ZipReader(d).entries()[0].name, u"Песня.txt"_s);
    }
    void namesFitThisComputer()
    {
        QCOMPARE(ZipReader::safePath(u"a/b/c.txt"_s), u"a/b/c.txt"_s);
        QVERIFY(ZipReader::safePath(u"a/../../b"_s).isNull());
        const QString p = ZipReader::place(u"/x"_s, u"Songs/con/a:b?.pro"_s);
        QVERIFY(p.startsWith(u"/x/Songs/"));
        QVERIFY(!p.mid(3).contains(u':') && !p.contains(u'?') && !p.contains(u"/con/"));
    }
    void entitiesAreRefused()
    {
        const QByteArray bomb = "<?xml version=\"1.0\"?><!DOCTYPE a [<!ENTITY x \"ha\"><!ENTITY y \"&x;&x;\">]><a>&y;</a>";
        QCOMPARE(failure([&] { XmlNode::parse(bomb); })->kind, Kind::XmlEntities);
        QStringEncoder wide(QStringConverter::Utf16, QStringConverter::Flag::WriteBom);
        const QByteArray other = wide(QString::fromLatin1(bomb));
        QVERIFY(failure([&] { XmlNode::parse(other); }));
        QCOMPARE(failure([&] { XmlNode::parse("<a><b></a>"); })->kind, Kind::XmlDamaged);
        QVERIFY(failure([&] { XmlNode::parse(QByteArray()); }));
        QVERIFY(failure([&] { XmlNode::parse(QByteArray("<a>").repeated(100000)); }));
    }
    void nodesAreFound()
    {
        const auto n = XmlNode::parse("<w:a xmlns:w='u' xmlns:r='v' w:k='1'><w:b>one &amp; two</w:b><c r:id='7'><b>x</b></c></w:a>");
        QCOMPARE(n->name, u"a"_s);
        QCOMPARE(n->attribute(u"k"_s), u"1"_s);
        QCOMPARE(n->first(u"b")->text, u"one & two"_s);
        QCOMPARE(n->at({u"c", u"b"})->text, u"x"_s);
        QCOMPARE(n->first(u"c")->attribute(u"r:id"_s), u"7"_s);
    }
    void encodingsAreRecognised()
    {
        const QString s = u"Привет, мир. Это проверка кодировки текста.\nВторая строка"_s;
        QCOMPARE(decodeText(s.toUtf8()), s);
        QCOMPARE(decodeText(QByteArray("\xEF\xBB\xBF") + s.toUtf8()), s);
        QStringEncoder wide(QStringConverter::Utf16, QStringConverter::Flag::WriteBom);
        const QByteArray w = wide(s);
        QCOMPARE(decodeText(w), s);
        QByteArray old;
        for (const QChar c : s) old += c.unicode() < 128 ? char(c.unicode()) : c.unicode() >= 0x410 && c.unicode() <= 0x44F ? char(c.unicode() - 0x410 + 0xC0) : '?';
        QCOMPARE(decodeText(old), s);
        QCOMPARE(decodeText({}), QString());
    }
};
AMVON_TEST(ArchiveTests)
#include "ArchiveTests.moc"
