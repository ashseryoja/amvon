#pragma once
#include "PropertySheet.h"
#include <QTimer>

namespace amvon::editor {

/// Restyles the words of many slides at once, without opening the editor. Behind the popover “Quick text style”.
class QuickStyle : public PropertySheet {
    Q_OBJECT
    QML_ELEMENT
    /// Also the slides that are not chosen.
    Q_PROPERTY(bool whole READ whole WRITE setWhole NOTIFY changed)
    Q_PROPERTY(int picked READ picked NOTIFY changed)
    /// Name of the text boxes to change; empty means every text box.
    Q_PROPERTY(QString box READ box WRITE setBox NOTIFY changed)
    /// Names shared by text boxes, for “only the translation”.
    Q_PROPERTY(QStringList names READ names NOTIFY changed)
    /// The first of the slides, already showing a change that is still being dragged.
    Q_PROPERTY(QVariant slide READ slide NOTIFY changed)
    Q_PROPERTY(double ratio READ ratio NOTIFY changed)
    /// On how many slides the words do not fit.
    Q_PROPERTY(int tight READ tight NOTIFY changed)
    Q_PROPERTY(bool hasText READ hasText NOTIFY changed)
public:
    explicit QuickStyle(QObject *parent = nullptr) : QuickStyle(AppContext::instance()->documents()->current(), AppContext::instance()->documents()->selectedCues(), parent) {}
    QuickStyle(PresentationDocument *doc, const QSet<QString> &chosen, QObject *parent = nullptr);
    ~QuickStyle() override { commit(); }
    bool whole() const { return all; }
    void setWhole(bool v);
    int picked() const { return int(chosen.size()); }
    const QString &box() const { return only; }
    void setBox(const QString &v);
    QStringList names() const;
    QVariant slide() const { return shown ? QVariant::fromValue(*shown) : QVariant(); }
    double ratio() const { return shown && shown->size().width > 0 ? shown->size().height / shown->size().width : 0.5625; }
    int tight() const { return tooTight; }
    bool hasText() const { return sample().has_value() || !only.isEmpty(); }
    Q_INVOKABLE void applyTheme(const QVariant &theme);
    /// Writes changes down. One undo step per drag: the file changes when the mouse button is let go.
    Q_INVOKABLE void commit();
signals:
    void changed();
protected:
    void undo() override { commit(); if (doc) doc->undo(); }
    void redo() override { commit(); if (doc) doc->redo(); }
private:
    using Change = std::function<void(ProElement &)>;
    QList<ProSlide> slides() const;
    bool matches(const ProElement &e) const { return isTextBox(e) && (only.isEmpty() || e.name() == only); }
    std::optional<ProElement> sample() const;
    void reload();
    void change(const QString &name, const Change &f);
    void put(ProSlide &s, const Change &f) const;
    QPointer<PresentationDocument> doc;
    QSet<QString> chosen;
    bool all = true;
    QString only;
    std::optional<ProSlide> shown;
    int tooTight = 0;
    QList<std::pair<QString, Change>> pending;
    QTimer poll;
};

/// The presentation open in Show, for the button in the bar.
class OpenPresentation : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool hasSlides READ hasSlides NOTIFY changed)
public:
    explicit OpenPresentation(QObject *parent = nullptr);
    bool hasSlides() const { return has; }
signals:
    void changed();
    /// Another one was opened, or none is.
    void replaced();
private:
    void look();
    QPointer<PresentationDocument> doc;
    bool has = false;
};

} // namespace amvon::editor
