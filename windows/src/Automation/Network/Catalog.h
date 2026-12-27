#pragma once
#include "Core/Feature.h"

namespace amvon {

/// Gives presentations short identifiers for the network. Clients never send or see file paths, so they cannot ask for other files.
class Catalog {
public:
    explicit Catalog(AppContext *c) : context(c) {}
    static QString id(const QString &path);
    /// Files that really are inside the library: a link pointing out of it does not count.
    QStringList presentations(const Library &library);
    const Library *library(const QString &id) const;
    std::optional<QString> path(const QString &id);
    /// Throws `ActionError`.
    PresentationDocument *document(const QString &id);
    /// Identifier of a presentation named by path in a playlist or on air; nothing when it is outside the libraries.
    std::optional<QString> idOf(const QString &path);
private:
    /// Whether a path is a presentation directly inside a library, with no link leading out of it.
    bool isInside(const QString &path) const;
    AppContext *context;
    QHash<QString, QString> known;
};

} // namespace amvon
