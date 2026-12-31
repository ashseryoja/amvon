#pragma once
#include "Core/RowList.h"
#include "Interchange/Lyrics.h"
#include <QObject>
#include <QTimer>
#include <qqmlregistration.h>

namespace amvon {

class PagesModel;

/// The page “Paste text”: text being turned into slides. What was entered stays while the user looks at another page.
class DraftModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString title MEMBER title NOTIFY changed)
    Q_PROPERTY(QString text MEMBER text NOTIFY changed)
    Q_PROPERTY(QString second MEMBER second NOTIFY changed)
    /// What the presentation is called if nobody says otherwise.
    Q_PROPERTY(QString name READ name NOTIFY slidesChanged)
    /// Rows of {slide, group, words}.
    Q_PROPERTY(amvon::RowList *slides READ slides CONSTANT)
    Q_PROPERTY(int count READ count NOTIFY slidesChanged)
public:
    explicit DraftModel(PagesModel *p);
    Q_INVOKABLE void appear();
    Q_INVOKABLE void load();
    Q_INVOKABLE void create();
    RowList *slides() { return &list; }
    int count() const { return list.count(); }
    /// The given title, or the one in the text, or its first line.
    QString name() const { return name(made); }
    QString name(const LyricDeck &d) const;
    QString title, text, second;
signals:
    void changed();
    void slidesChanged();
private:
    void update();
    PagesModel *const pages;
    RowList list{{"slide", "group", "words"}};
    LyricDeck made;
    QTimer wait;
    int round = 0;
};

} // namespace amvon
