#pragma once
#include "Work.h"
#include <QByteArray>
#include <QHash>
#include <QList>

namespace amvon {

/// A small XML tree for documents of modest size. Entities a file defines itself are refused.
class XmlNode {
public:
    /// Name without its namespace prefix.
    QString name;
    /// Without prefixes too, except “r:”, which Office files need.
    QHash<QString, QString> attributes;
    QList<std::shared_ptr<XmlNode>> children;
    QString text;

    const XmlNode *first(QStringView name) const;
    QList<const XmlNode *> all(QStringView name) const;
    const XmlNode *at(std::initializer_list<QStringView> path) const;
    QString attribute(const QString &n) const { return attributes.value(n); }
    bool has(const QString &n) const { return attributes.contains(n); }

    static std::shared_ptr<const XmlNode> parse(const QByteArray &data);
};

/// Reads XML piece by piece.
class XmlReader {
public:
    virtual ~XmlReader() = default;
    void run(const QByteArray &data);
protected:
    /// Names and attributes without prefixes. `lang` of `xml:lang` too.
    virtual void start(const QString &, const QHash<QString, QString> &) {}
    virtual void end(const QString &) {}
    virtual void characters(const QString &) {}
};

/// Decodes text files of unknown origin: byte order marks first, then UTF-8, then what the bytes look like.
std::optional<QString> decodeText(const QByteArray &d);
/// A code page of old Windows and DOS programs: 1251, 1252, 437, 866.
QString decodePage(const QByteArray &d, int page);

} // namespace amvon
