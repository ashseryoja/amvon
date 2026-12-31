#pragma once
#include "Automation/AutomationModel.h"
#include "Core/RowList.h"
#include "DateWords.h"

namespace amvon {

/// The Calendar window: what is scheduled, the event that is open, what comes and what ran.
class CalendarPage : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(amvon::RowList *events READ eventRows CONSTANT)
    Q_PROPERTY(QString selected READ selectedID WRITE select NOTIFY changed)
    Q_PROPERTY(amvon::UndoHub *undo READ undo CONSTANT)
    // The open event.
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    /// What it is called when it has no name of its own.
    Q_PROPERTY(QString plainName READ plainName NOTIFY changed)
    Q_PROPERTY(QVariant command READ command WRITE setCommand NOTIFY changed)
    Q_PROPERTY(bool isWeekly READ isWeekly WRITE setWeekly NOTIFY changed)
    /// [{day, title, name, on}], from the day the week begins with here.
    Q_PROPERTY(QVariantList days READ days NOTIFY changed)
    Q_PROPERTY(QString time READ time NOTIFY changed)
    /// How late a missed event may still run, in seconds.
    Q_PROPERTY(int limit READ limit WRITE setLimit NOTIFY changed)
    Q_PROPERTY(QVariantList limits READ limits CONSTANT)
    /// [{time, text}] and [{time, text, isProblem}]
    Q_PROPERTY(QVariantList coming READ coming NOTIFY changed)
    Q_PROPERTY(QVariantList done READ done NOTIFY changed)
public:
    explicit CalendarPage(QObject *parent = nullptr);
    RowList *eventRows() { return &rows; }
    UndoHub *undo() const { return &model->calendarUndo; }
    const QString &selectedID() const { return selected; }
    void select(const QString &id) { if (id == selected) return; selected = id; emit changed(); }
    QString name() const { const auto *e = opened(); return e ? e->name : QString(); }
    void setName(const QString &v) { edit([&](auto &e) { e.name = v.trimmed(); }); }
    QString plainName() const { const auto *e = opened(); return e && e->command ? model->text.title(*e->command) : QString(); }
    QVariant command() const { const auto *e = opened(); return e ? commandValue(e->command) : QVariant(); }
    void setCommand(const QVariant &v) { edit([&](auto &e) { e.command = commandOf(v); }); }
    bool isWeekly() const { const auto *e = opened(); return e && e->when.isWeekly; }
    void setWeekly(bool v);
    QVariantList days() const;
    QString time() const;
    int limit() const { return int(model->scheduler.limit()); }
    void setLimit(int v) { model->scheduler.setLimit(v); }
    static QVariantList limits();
    QVariantList coming() const;
    QVariantList done() const;
    Q_INVOKABLE void add();
    Q_INVOKABLE void duplicate(const QString &id);
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void shift(const QString &id, int by) { model->events.move(QUuid(id), by); }
    /// In front of another, or to the end when that is empty.
    Q_INVOKABLE void move(const QString &id, const QString &before) { model->events.moveBefore(QUuid(id), before.isEmpty() ? std::nullopt : std::optional(QUuid(before))); }
    Q_INVOKABLE void setOn(const QString &id, bool on);
    Q_INVOKABLE void toggleDay(int day);
    /// The next or previous event of the list.
    Q_INVOKABLE void step(int by);
    /// False when it cannot be understood.
    Q_INVOKABLE bool writeTime(const QString &text);
    /// Arrow keys: changes the part the cursor is in and says where that part is now, [start, end].
    Q_INVOKABLE QVariantList stepTime(int cursor, int by);
    Q_INVOKABLE void runNow();

    static QString words(const ScheduledEvent::When &w, const DateWords &d);
signals:
    void changed();
private:
    const ScheduledEvent *opened() const { return model->scheduler.store.find(QUuid(selected)); }
    /// `what`: the field whose changes are one step while they follow each other at once.
    void edit(const std::function<void(ScheduledEvent &)> &f, const QString &what = {}) { model->events.change(QUuid(selected), f, what); }
    void setWhen(const ScheduledEvent::When &w, const QString &what = {}) { edit([&](auto &e) { e.when = w; }, what); }
    void setMoment(const QDateTime &t, const QString &what = {});
    QDateTime moment() const;
    QString title(const ScheduledEvent &e) const { return !e.name.isEmpty() ? e.name : e.command ? model->text.title(*e.command) : QStringLiteral("New event"); }
    void update();
    AutomationModel *model;
    DateWords dates = DateWords::here();
    RowList rows{{"name", "when", "isOn", "needsAction", "isPast"}};
    QString selected;
    QTimer midnight; ///< "Today" becomes something else
};

} // namespace amvon
