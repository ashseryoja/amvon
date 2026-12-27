#include "Work.h"
#include <QEventLoop>
#include <QThreadPool>

namespace amvon {

QString Failure::text() const
{
    const QString q = QStringLiteral("“") + name + QStringLiteral("”");
    switch (kind) {
    case Kind::Unreadable: return q + QStringLiteral(" is damaged or not what its name says.");
    case Kind::Locked: return q + QStringLiteral(" is protected with a password. Save a copy without it and try again.");
    case Kind::Empty: return q + QStringLiteral(" has nothing to import.");
    case Kind::UnknownKind: return q + QStringLiteral(" is a kind of file Amvon cannot import.");
    case Kind::TooLarge: return q + QStringLiteral(" is too large to import.");
    case Kind::OldOffice: return q + QStringLiteral(" is in the old Office format. Save it as .docx or .pptx and try again.");
    case Kind::Missing: return q + QStringLiteral(" does not exist or cannot be opened.");
    case Kind::Disk: return name.isEmpty() ? QStringLiteral("The file could not be written.") : name;
    case Kind::NoSpace: return QStringLiteral("There is not enough free space on the disk.");
    case Kind::XmlDamaged: return QStringLiteral("The XML in this file is damaged.");
    case Kind::XmlEntities: return QStringLiteral("This file defines its own XML entities, which can be used to attack a program, so it was not opened.");
    case Kind::NotAnArchive: return QStringLiteral("This is not a valid archive, or it is cut off.");
    case Kind::ArchiveDamaged: return q + QStringLiteral(" inside the archive is damaged.");
    case Kind::UnsafePath: return QStringLiteral("The archive tries to write outside its own folder (“") + name.left(80) + QStringLiteral("”), so it was not opened.");
    case Kind::ArchiveTooLarge: return q + QStringLiteral(" unpacks to an unreasonable size, so it was not opened.");
    case Kind::Encrypted: return q + QStringLiteral(" is protected with a password.");
    case Kind::NoWorkspace: return q + QStringLiteral(" holds no Amvon workspace.");
    case Kind::NoProPresenter: return q + QStringLiteral(" holds no ProPresenter workspace.");
    case Kind::Newer: return q + QStringLiteral(" was made by a newer version of Amvon.");
    case Kind::Unsupported: return q + QStringLiteral(" uses a compression method this app cannot read.");
    case Kind::ArchiveMissing: return q + QStringLiteral(" is missing from the archive.");
    case Kind::BibleUnknown: return q + QStringLiteral(" is not a Bible text Amvon can read. It opens USFM, OSIS and Zefania XML files, ProPresenter modules (bible.db3) and SoftProjector .spb files.");
    case Kind::BibleEmpty: return QStringLiteral("No verses were found in ") + q + QStringLiteral(".");
    case Kind::BibleTooLarge: return q + QStringLiteral(" is too large for a Bible text.");
    case Kind::ModuleLocked: return q + QStringLiteral(" is protected or damaged. Amvon opens modules you made yourself, not those installed by ProPresenter.");
    case Kind::ModuleDamaged: return QStringLiteral("The Bible module ") + q + QStringLiteral(" is damaged or incomplete, so it was not added.");
    case Kind::ModuleSeveral: return q + QStringLiteral(" holds several Bible modules. Choose one of them.");
    case Kind::SiteAddress: return QStringLiteral("This is not a website address.");
    case Kind::SiteNotSecure: return QStringLiteral("Only https:// addresses are used, so nobody can change the text on the way.");
    case Kind::SiteUnreachable: return QStringLiteral("The website could not be read. ") + name;
    case Kind::SiteTooLarge: return QStringLiteral("The website sent more than a Bible text can be, so the download was stopped.");
    case Kind::SiteNotABible: return QStringLiteral("No Bible text was found at ") + name + QStringLiteral(".");
    case Kind::SiteIncomplete: return QStringLiteral("The download is not complete: ") + name + QStringLiteral(". Nothing was changed.");
    }
    return name;
}

namespace {
/// Threads of our own: work here may wait for the main thread, and must not hold up those who draw.
QThreadPool &pool()
{
    static QThreadPool *p = [] { auto *q = new QThreadPool; q->setMaxThreadCount(12); q->setThreadPriority(QThread::LowPriority); return q; }();
    return *p;
}
}
void work::start(std::function<void()> f) { pool().start(std::move(f)); }
void work::waitForAll()
{
    // It may be waiting for the main thread, which is here.
    while (!pool().waitForDone(5)) QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
}

} // namespace amvon
