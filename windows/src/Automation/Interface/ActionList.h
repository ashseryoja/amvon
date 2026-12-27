#pragma once
#include "Automation/AutomationModel.h"
#include "Core/RowList.h"

namespace amvon {

/// Everything a cue, event or button can do, for the list that opens to pick from.
class ActionList : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QStringList sections READ sectionNames CONSTANT)
    Q_PROPERTY(QString section READ sectionName WRITE setSection NOTIFY changed)
    Q_PROPERTY(QString search READ searched WRITE setSearch NOTIFY changed)
    /// The presentation whose slides are listed; empty: none.
    Q_PROPERTY(QString presentation READ presentationName NOTIFY changed)
    Q_PROPERTY(bool isInside READ isInside NOTIFY changed)
    /// The page with fields of its own instead of a list.
    Q_PROPERTY(bool isTyped READ isTyped NOTIFY changed)
    Q_PROPERTY(amvon::RowList *rows READ rowList CONSTANT)
public:
    explicit ActionList(QObject *parent = nullptr);
    QStringList sectionNames() const;
    const QString &sectionName() const { return section; }
    void setSection(const QString &v);
    const QString &searched() const { return search; }
    void setSearch(const QString &v);
    QString presentationName() const;
    bool isInside() const { return !inside.isEmpty(); }
    bool isTyped() const;
    RowList *rowList() { return &rows; }
    /// Chooses this row: opens a presentation, or `picked` comes.
    Q_INVOKABLE void choose(int row);
    Q_INVOKABLE void leave();

    // MIDI typed by hand.
    Q_INVOKABLE static QString noteName(int note) { return MidiMessage::noteName(note); }
    /// `kind`: note, noteOff, control, program.
    Q_INVOKABLE void pickMidi(const QString &kind, int channel, int number, int value);
    /// False when these bytes are no message.
    Q_INVOKABLE bool pickBytes(const QString &text);
signals:
    void changed();
    void picked(const QVariant &command);
private:
    void update();
    AutomationModel *model;
    QList<CommandText::Section> all;
    QString section, search, inside;
    RowList rows{{"title", "detail", "symbol", "slide", "leadsOn"}};
    /// What each row does, in the same order: a command, or the path of a presentation.
    QList<std::variant<Command, QString>> deeds;
};

} // namespace amvon
