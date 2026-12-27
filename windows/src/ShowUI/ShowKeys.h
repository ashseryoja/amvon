#pragma once
#include <QObject>

class QKeyEvent;

namespace amvon {

class ShowModel;

/// Keys that drive the show. They work wherever the pointer is, unless text is being typed or a menu or sheet is open.
class ShowKeys : public QObject {
    Q_OBJECT
public:
    explicit ShowKeys(ShowModel *m, QObject *parent = nullptr) : QObject(parent), model(m) {}
    /// By the place of the key, as Mac key numbers: they work with a Russian or Armenian layout too.
    bool press(int code, bool shift = false);
    /// The letter or digit on this key, empty for others.
    static QString name(int code);
    /// Cut, copy, paste and select all by the place of the key.
    bool clip(int code);
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    bool take(QKeyEvent *e);
    ShowModel *model;
};

} // namespace amvon
