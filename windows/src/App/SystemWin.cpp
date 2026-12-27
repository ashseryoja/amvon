#include "System.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QMutex>
#include <QQuickWindow>
#include <windows.h>
#include <dbghelp.h>
#include <dwmapi.h>
#include <shobjidl.h>

namespace amvon::platform {

static wchar_t problems[MAX_PATH * 4] = L"";

void prepare()
{
    SetCurrentProcessExplicitAppUserModelID(L"Amvon.Amvon");
    // The installer looks for this name before it replaces files. It lives as long as the program does.
    CreateMutexW(nullptr, FALSE, L"Amvon-is-running");
    // A drive without a disc or an unplugged stick must not stop the show with a question of the system.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
    // Pictures are shown by a thread of their own, so that a busy window does not stop the outputs.
    if (qEnvironmentVariableIsEmpty("QSG_RENDER_LOOP")) qputenv("QSG_RENDER_LOOP", "threaded");
}

static LONG WINAPI crashed(EXCEPTION_POINTERS *e)
{
    using Write = BOOL(WINAPI *)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE, PMINIDUMP_EXCEPTION_INFORMATION, PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);
    if (HMODULE lib = LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        if (auto write = reinterpret_cast<Write>(reinterpret_cast<void *>(GetProcAddress(lib, "MiniDumpWriteDump")))) {
            HANDLE f = CreateFileW(problems, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (f != INVALID_HANDLE_VALUE) {
                MINIDUMP_EXCEPTION_INFORMATION i{GetCurrentThreadId(), e, FALSE};
                write(GetCurrentProcess(), GetCurrentProcessId(), f, MiniDumpNormal, &i, nullptr, nullptr);
                CloseHandle(f);
            }
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static QFile *file = nullptr;
static QtMessageHandler before = nullptr;
static void log(QtMsgType type, const QMessageLogContext &c, const QString &text)
{
    static QMutex mutex;
    if (type != QtDebugMsg && file) {
        QMutexLocker lock(&mutex);
        if (file->size() < 4 * 1024 * 1024) {
            file->write((QDateTime::currentDateTime().toString(Qt::ISODateWithMs) + QStringLiteral("  ") + text + QStringLiteral("\r\n")).toUtf8());
            file->flush();
        }
    }
    if (before) before(type, c, text);
}

void keepProblems(const QString &folder)
{
    QDir dir(folder);
    if (!dir.mkpath(QStringLiteral("."))) return;
    const QString name = dir.filePath(QStringLiteral("Log.txt"));
    if (QFileInfo(name).size() > 1024 * 1024) { QFile::remove(name + QStringLiteral(".old")); QFile::rename(name, name + QStringLiteral(".old")); }
    file = new QFile(name);
    if (!file->open(QIODevice::WriteOnly | QIODevice::Append)) { delete file; file = nullptr; }
    before = qInstallMessageHandler(log);

    auto old = dir.entryList({QStringLiteral("Crash *.dmp")}, QDir::Files, QDir::Name);
    while (old.size() > 4) dir.remove(old.takeFirst());
    const QString crash = QDir::toNativeSeparators(dir.absoluteFilePath(QStringLiteral("Crash %1.dmp").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss")))));
    if (crash.size() < int(std::size(problems))) { crash.toWCharArray(problems); problems[crash.size()] = 0; SetUnhandledExceptionFilter(crashed); }
    // After a crash or a hang only, not after an update or a restart of the computer.
    RegisterApplicationRestart(L"", RESTART_NO_PATCH | RESTART_NO_REBOOT);
}

void dress(QQuickWindow *w)
{
    const auto h = reinterpret_cast<HWND>(w->winId());
    const BOOL dark = TRUE;
    // 20 since Windows 10 2004, 19 before. Names are not in the headers of older kits.
    if (FAILED(DwmSetWindowAttribute(h, 20, &dark, sizeof dark))) DwmSetWindowAttribute(h, 19, &dark, sizeof dark);
    const COLORREF line = RGB(38, 38, 38), title = RGB(0, 0, 0);
    DwmSetWindowAttribute(h, 34, &line, sizeof line);   // border: Windows 11
    DwmSetWindowAttribute(h, 35, &title, sizeof title); // title: Windows 11
}

void allowOthersToFront() { AllowSetForegroundWindow(ASFW_ANY); }

} // namespace amvon::platform
