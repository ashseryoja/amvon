#pragma once
#include "Core/Feature.h"
#include <QJsonObject>

namespace amvon {

class Catalog;

struct ActionError {
    int status = 400;
    QString message;
};

/// Turns the words of a remote request (`{"action": "next"}`) into something the program does. HTTP, WebSocket and OSC all use it.
class RemoteActions {
public:
    RemoteActions(AppContext *c, Catalog *catalog) : context(c), catalog(catalog) {}
    /// Throws `ActionError`.
    void run(const QJsonObject &o);
    /// Timers used to be called messages here; controllers set up then keep working.
    static std::optional<OutputLayer> layer(const QString &name);
    static QString name(OutputLayer l);
private:
    void command(const Command &c, const char *failure = "This cannot be done now");
    AppContext *context;
    Catalog *catalog;
};

} // namespace amvon
