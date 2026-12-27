#pragma once
#include "Auth.h"
#include "Http.h"
#include <QThread>
#include <QThreadPool>

namespace amvon {

/// HTTP and WebSocket on one port, on a thread of its own. Requests that passed the checks go to `handler`.
class NetworkServer {
public:
    struct State {
        enum class Kind { Stopped, Starting, Running, Failed };
        Kind kind = Kind::Stopped;
        quint16 port = 0;
        QString problem;
        bool operator==(const State &) const = default;
    };
    using Answer = std::function<void(const HttpResponse &)>;
    using Reply = std::function<void(const QByteArray &)>;
    static constexpr int maxClients = 96, maxPerAddress = 24;

    explicit NetworkServer(Auth *auth);
    ~NetworkServer();
    /// All of these are called on the server's thread. Answers may be given on any thread, also much later. Set them before `start`.
    std::function<void(const HttpRequest &, const PairedDevice &, Answer)> handler;
    std::function<void(const QByteArray &text, const PairedDevice &, Reply)> socketHandler;
    std::function<void(const State &)> stateChanged;
    std::function<void(const QHash<QUuid, int> &)> socketsChanged;

    /// `address` empty listens on every network. Port 0 picks a free one. `names`: besides addresses and `localhost`, what this computer answers to.
    void start(const QString &address, quint16 port, const QStringList &names);
    void stop();
    /// Sends the full state of a topic to every open socket, and to each new one when it connects.
    void publish(const QByteArray &topic, const QByteArray &data);
private:
    class Worker;
    friend class Client;
    QThread thread;
    Worker *worker;
};

} // namespace amvon
