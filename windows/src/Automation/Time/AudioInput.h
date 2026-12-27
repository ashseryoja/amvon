#pragma once
#include "Timecode.h"
#include <QObject>
#include <functional>
#include <QThread>
#include <memory>

namespace amvon {

/// Listens to one audio input and decodes timecode away from the main thread.
class AudioInput {
public:
    struct Device { QString id, name; };
    static QList<Device> all();
    /// Asks the system for the permission to listen; `answer` comes on the main thread, perhaps much later.
    static void askPermission(QObject *home, std::function<void(bool)> answer);
    /// Both functions are called on the thread of `home`. `failed` gets the name of the device, or nothing when it is not there.
    AudioInput(QObject *home, const QString &device, int channel, std::optional<Timecode::Rate> rate, std::function<void(const Timecode &)> found, std::function<void(const QString &)> failed);
    ~AudioInput();
private:
    class Listener;
    std::unique_ptr<QThread> thread;
    Listener *listener;
    std::shared_ptr<int> alive = std::make_shared<int>(0);
};

} // namespace amvon
