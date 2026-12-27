#pragma once
#include <QCoreApplication>
#include <QMetaObject>
#include <QString>
#include <QThread>
#include <atomic>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>

// Reading foreign files and long work: what can go wrong, how far it is, and how it is stopped.

namespace amvon {

/// Why something could not be read or written, in words for the user.
struct Failure : std::exception {
    enum class Kind {
        // Files
        Unreadable, Locked, Empty, UnknownKind, TooLarge, OldOffice, Missing, Disk, NoSpace, NoWorkspace, NoProPresenter, Newer,
        // XML
        XmlDamaged, XmlEntities,
        // Archives
        NotAnArchive, ArchiveDamaged, UnsafePath, ArchiveTooLarge, Encrypted, Unsupported, ArchiveMissing,
        // Bible texts
        BibleUnknown, BibleEmpty, BibleTooLarge, ModuleLocked, ModuleDamaged, ModuleSeveral,
        // Websites
        SiteAddress, SiteNotSecure, SiteUnreachable, SiteTooLarge, SiteNotABible, SiteIncomplete
    };
    Kind kind;
    /// A file, a website or the rest of the sentence, depending on the kind.
    QString name;
    explicit Failure(Kind kind, const QString &name = {}) : kind(kind), name(name) {}
    QString text() const;
    bool operator==(const Failure &o) const { return kind == o.kind && name == o.name; }
    const char *what() const noexcept override { return "amvon::Failure"; }
};
/// Thrown when the user has stopped the work.
struct Stopped {};

/// Tells work that it is no longer wanted. Copies belong together.
class StopSign {
    std::shared_ptr<std::atomic_bool> on = std::make_shared<std::atomic_bool>(false);
public:
    void stop() { on->store(true); }
    bool isOn() const { return on->load(); }
    /// Ends the work if it is not wanted any more.
    void check() const { if (isOn()) throw Stopped(); }
};

struct Progress {
    QString text;
    qint64 done = 0, total = 0;
    bool operator==(const Progress &) const = default;
};
using ProgressReport = std::function<void(const Progress &)>;
inline void tell(const ProgressReport &f, const QString &text, qint64 done = 0, qint64 total = 0) { if (f) f({text, done, total}); }

namespace work {
/// Runs something in the main thread, where the workspace, the documents and the live state live, and waits for it. Errors come back to the caller.
template<class F> auto onMain(F f) -> std::invoke_result_t<F>
{
    using R = std::invoke_result_t<F>;
    if (QThread::currentThread() == QCoreApplication::instance()->thread()) return f();
    std::exception_ptr error;
    if constexpr (std::is_void_v<R>) {
        QMetaObject::invokeMethod(QCoreApplication::instance(), [&] { try { f(); } catch (...) { error = std::current_exception(); } }, Qt::BlockingQueuedConnection);
        if (error) std::rethrow_exception(error);
    } else {
        std::optional<R> out;
        QMetaObject::invokeMethod(QCoreApplication::instance(), [&] { try { out.emplace(f()); } catch (...) { error = std::current_exception(); } }, Qt::BlockingQueuedConnection);
        if (error) std::rethrow_exception(error);
        return std::move(*out);
    }
}
/// Runs something in another thread.
void start(std::function<void()> f);
/// Work under way ends before the program does. Stop it first.
void waitForAll();
/// Works in another thread, then tells the result in the main thread, unless `owner` is gone or the work was stopped by then. `failed` gets the reason in words.
template<class F, class Done> void run(QObject *owner, const StopSign &sign, F f, Done done, std::function<void(const QString &)> failed = {});
}

} // namespace amvon

#include <QPointer>

template<class F, class Done> void amvon::work::run(QObject *owner, const StopSign &sign, F f, Done done, std::function<void(const QString &)> failed)
{
    const QPointer<QObject> alive(owner);
    start([alive, sign, f, done, failed] {
        auto home = [&](auto g) { QMetaObject::invokeMethod(QCoreApplication::instance(), [alive, sign, g] { if (alive && !sign.isOn()) g(); }, Qt::QueuedConnection); };
        try {
            if constexpr (std::is_void_v<std::invoke_result_t<F>>) { f(); home([done] { done(); }); }
            else { auto r = std::make_shared<std::invoke_result_t<F>>(f()); home([done, r] { done(*r); }); }
        } catch (const Stopped &) {
        } catch (const Failure &e) { if (failed) home([failed, t = e.text()] { failed(t); });
        } catch (const std::exception &) { if (failed) home([failed] { failed(QStringLiteral("There is not enough memory for this.")); }); }
    });
}
