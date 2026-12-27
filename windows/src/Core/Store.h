#pragma once
#include "Json.h"
#include <QObject>
#include <QTimer>

namespace amvon {

/// What all lists of settings have in common. Listen to `changed`.
class StoreBase : public QObject {
    Q_OBJECT
public:
    explicit StoreBase(const QString &path, QObject *parent = nullptr);
    /// Writes at once if something is waiting to be written.
    void flush() { if (pending.isActive()) save(); }
    void save();
    const QString &path() const { return file; }
signals:
    void changed();
protected:
    void load();
    void schedule() { pending.start(); emit changed(); }
    virtual QJsonArray encode() const = 0;
    virtual bool decode(const QJsonArray &a) = 0;
private:
    QString file;
    QTimer pending;
};

/// A list saved as one JSON file. Writes are atomic and wait for a pause; an unreadable file is set aside, never overwritten.
template<class T> class Store final : public StoreBase {
public:
    explicit Store(const QString &path, QList<T> defaults = {}, QObject *parent = nullptr) : StoreBase(path, parent), list(std::move(defaults)) { load(); }
    const QList<T> &items() const { return list; }
    void set(const QList<T> &l) { if (l == list) return; list = l; schedule(); }
    /// `store.edit([&](auto &l) { l.append(x); })`
    template<class F> void edit(F change) { QList<T> l = list; change(l); set(l); }
    /// The entry with this identifier. The pointer lives until the list changes.
    template<class ID> const T *find(const ID &id) const { for (const auto &x : list) if (x.id == id) return &x; return nullptr; }
    template<class ID> qsizetype indexOf(const ID &id) const { for (qsizetype i = 0; i < list.size(); ++i) if (list[i].id == id) return i; return -1; }
    /// Changes one entry; nothing happens when it is not there.
    template<class ID, class F> bool editItem(const ID &id, F change) { const auto i = indexOf(id); if (i < 0) return false; edit([&](QList<T> &l) { change(l[i]); }); return true; }
protected:
    QJsonArray encode() const override { return json::write(list).toArray(); }
    bool decode(const QJsonArray &a) override { QList<T> l; if (!json::read(QJsonValue(a), l)) return false; list = std::move(l); return true; }
private:
    QList<T> list;
};

} // namespace amvon
