#pragma once
#include "NDITypes.h"
#include <QLibrary>
#include <QString>
#include <QUrl>

namespace amvon {

/// The NDI library of its makers, opened the first time a signal is sent. Amvon does not contain it: it comes with the free NDI Tools.
class NDILibrary {
public:
    static QUrl download() { return QUrl(QStringLiteral("https://ndi.video/tools/")); }
    static QString notice() { return QStringLiteral("NDI® is a registered trademark of Vizrt NDI AB."); }
    /// Nothing until it is needed, and when the computer has none. Works on any thread.
    static const NDILibrary *shared();
    static bool isInstalled() { return !find().isEmpty(); }
    /// Where the library lies: the place its installer names, or inside one of NDI's own tools.
    static QString find();

    ndi::SendCreate create = nullptr;
    ndi::SendDestroy destroy = nullptr;
    ndi::SendVideo video = nullptr;
    ndi::SendAudio audio = nullptr;
    ndi::SendConnections connections = nullptr;
    ndi::SendSource source = nullptr;
    ndi::SendTally tally = nullptr;     ///< may be missing
    QString version;
    template<class F> F function(const char *name) const { return reinterpret_cast<F>(const_cast<QLibrary &>(library).resolve((QByteArrayLiteral("NDIlib_") + name).constData())); }
private:
    explicit NDILibrary(const QString &path);
    bool isReady = false;
    QLibrary library;
};

} // namespace amvon
