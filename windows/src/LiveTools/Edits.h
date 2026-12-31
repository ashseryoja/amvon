#pragma once
#include "Tools.h"
#include <QPointer>
#include <QSizeF>

// One entry as its page edits it. The pages only show these values and hand changes back.

namespace amvon {

/// What a timer counts. Without an identifier: a new one that is added at the end.
class TimerEdit : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString timer READ timer WRITE setTimer NOTIFY changed)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    /// "countdown", "until", "elapsed"
    Q_PROPERTY(QString type READ type WRITE setType NOTIFY changed)
    /// The length, the time of day or the start.
    Q_PROPERTY(double seconds READ seconds WRITE setSeconds NOTIFY changed)
    /// Where counting up ends; 0: nowhere.
    Q_PROPERTY(double to READ to WRITE setTo NOTIFY changed)
    Q_PROPERTY(bool hasEnd READ hasEnd NOTIFY changed)
    Q_PROPERTY(bool overruns READ overruns WRITE setOverruns NOTIFY changed)
    // Of one that exists: what it shows now.
    Q_PROPERTY(QString time READ time NOTIFY ticked)
    Q_PROPERTY(QVariant color READ color NOTIFY ticked)
    Q_PROPERTY(bool running READ running NOTIFY ticked)
    Q_PROPERTY(bool canReset READ canReset NOTIFY ticked)
public:
    explicit TimerEdit(QObject *parent = nullptr);
    QString timer() const { return id.isNull() ? QString() : text(id); }
    void setTimer(const QString &v);
    QString name() const { return spec.name; }
    void setName(const QString &v) { change([&](TimerSpec &t) { t.name = v; }, QStringLiteral("name")); }
    QString type() const;
    void setType(const QString &v);
    double seconds() const { return spec.kind.seconds; }
    void setSeconds(double v) { change([&](TimerSpec &t) { t.kind.seconds = v; }, QStringLiteral("seconds")); }
    double to() const { return spec.kind.to.value_or(0); }
    void setTo(double v) { change([&](TimerSpec &t) { t.kind.to = v > 0 ? std::optional(qMax(v, t.kind.seconds + 1)) : std::nullopt; }, QStringLiteral("to")); }
    bool hasEnd() const { return timing::hasEnd(spec); }
    bool overruns() const { return spec.allowsOverrun; }
    void setOverruns(bool v) { change([&](TimerSpec &t) { t.allowsOverrun = v; }); }
    Q_INVOKABLE QString add();
    /// Begins a new one again.
    Q_INVOKABLE void renew();
    QString time() const { return tools ? tools->context->live()->timerText().value(id) : QString(); }
    QVariant color() const;
    bool running() const { return tools && tools->engine->run(id).phase == TimerRun::Phase::Running; }
    bool canReset() const { return tools && tools->engine->run(id) != TimerRun(); }
signals:
    void changed();
    void ticked();
private:
    void read();
    /// `what`: the field that is typed in, whose changes are one step of undo while they follow each other at once.
    void change(const std::function<void(TimerSpec &)> &f, const QString &what = {});
    QPointer<LiveTools> tools;
    QUuid id;
    TimerSpec spec;
};

/// Format and colours: of one timer, or without an identifier those all others follow.
class StyleEdit : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString timer READ timer WRITE setTimer NOTIFY changed)
    /// This timer has a format and colours of its own.
    Q_PROPERTY(bool own READ own WRITE setOwn NOTIFY changed)
    Q_PROPERTY(int format READ format WRITE setFormat NOTIFY changed)
    Q_PROPERTY(QVariantList formats READ formats CONSTANT)
    /// [{seconds, color}]
    Q_PROPERTY(QVariantList warnings READ warnings NOTIFY changed)
    Q_PROPERTY(bool colorsOverrun READ colorsOverrun WRITE setColorsOverrun NOTIFY changed)
    Q_PROPERTY(QColor overrunColor READ overrunColor WRITE setOverrunColor NOTIFY changed)
public:
    explicit StyleEdit(QObject *parent = nullptr);
    QString timer() const { return id.isNull() ? QString() : text(id); }
    void setTimer(const QString &v) { if (QUuid(v) == id) return; id = QUuid(v); emit changed(); }
    bool own() const { return tools && !id.isNull() && tools->settings->hasStyle(id); }
    void setOwn(bool v);
    int format() const { return int(style().format); }
    void setFormat(int v) { change([v](TimerStyle &s) { s.format = TimerFormat(qBound(0, v, int(TimerFormat::Tenths))); }); }
    static QVariantList formats();
    QVariantList warnings() const;
    bool colorsOverrun() const { return style().overrunColor.has_value(); }
    void setColorsOverrun(bool v) { change([v](TimerStyle &s) { if (v != s.overrunColor.has_value()) s.overrunColor = v ? std::optional(timerOverrun) : std::nullopt; }); }
    QColor overrunColor() const { return style().overrunColor.value_or(timerOverrun).color(); }
    void setOverrunColor(const QColor &c) { change([&](TimerStyle &s) { s.overrunColor = ProColor(c); }, QStringLiteral("overrun")); }
    Q_INVOKABLE void setWarningTime(int i, double seconds) { change([&](TimerStyle &s) { if (i < s.warnings.size()) s.warnings[i].seconds = seconds; }, QStringLiteral("time%1").arg(i)); }
    Q_INVOKABLE void setWarningColor(int i, const QColor &c) { change([&](TimerStyle &s) { if (i < s.warnings.size()) s.warnings[i].color = ProColor(c); }, QStringLiteral("color%1").arg(i)); }
    Q_INVOKABLE void addWarning();
    Q_INVOKABLE void removeWarning(int i) { change([&](TimerStyle &s) { if (i < s.warnings.size()) s.warnings.removeAt(i); }); }
signals:
    void changed();
private:
    TimerStyle style() const { return !tools ? TimerStyle() : id.isNull() ? tools->settings->config().defaults.timerStyle : tools->settings->style(id); }
    void change(const std::function<void(TimerStyle &)> &f, const QString &what = {});
    QPointer<LiveTools> tools;
    QUuid id;
};

/// The slide behind a prop, or with `isLook` the one timers are drawn on, and one object of it.
class SlideEdit : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool isLook MEMBER look NOTIFY changed)
    Q_PROPERTY(QString prop READ prop WRITE setProp NOTIFY changed)
    Q_PROPERTY(QVariant slide READ slideValue NOTIFY changed)
    Q_PROPERTY(QSizeF canvas READ canvas NOTIFY changed)
    Q_PROPERTY(double proportion READ proportion NOTIFY changed)
    Q_PROPERTY(bool isLive READ isLive NOTIFY changed)
    /// Back to front: [{id, name, x, y, width, height, rotation}] for `BoxCanvas`, with {value, title} for the list of them.
    Q_PROPERTY(QVariantList objects READ objects NOTIFY changed)
    /// The identifier of the chosen object, or nothing.
    Q_PROPERTY(QString selected READ selected WRITE select NOTIFY changed)
    Q_PROPERTY(int index READ index NOTIFY changed)
    /// Everything the fields show about the chosen object; see `facts` in Edits.cpp.
    Q_PROPERTY(QVariantMap object READ facts NOTIFY changed)
    Q_PROPERTY(QVariantList sources READ sources NOTIFY changed)
    Q_PROPERTY(QStringList fonts READ fonts CONSTANT)
    // The prop itself
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    Q_PROPERTY(QString collection READ collection WRITE setCollection NOTIFY changed)
    Q_PROPERTY(QVariantMap transition READ transition WRITE setTransition NOTIFY changed)
    /// 0: it stays.
    Q_PROPERTY(double hidesAfter READ hidesAfter WRITE setHidesAfter NOTIFY changed)
    // The slide of the look
    Q_PROPERTY(bool covers READ covers WRITE setCovers NOTIFY changed)
    Q_PROPERTY(QColor background READ background WRITE setBackground NOTIFY changed)
    Q_PROPERTY(bool isStandard READ isStandard NOTIFY changed)
public:
    explicit SlideEdit(QObject *parent = nullptr);
    QString prop() const { return id.isNull() ? QString() : text(id); }
    void setProp(const QString &v);
    ProSlide slide() const;
    QVariant slideValue() const { return QVariant::fromValue(slide()); }
    QSizeF canvas() const { const auto s = slide().size(); return {s.width, s.height}; }
    double proportion() const { const auto s = slide().size(); return s.width > 0 ? s.height / s.width : 0.5625; }
    bool isLive() const;
    QVariantList objects() const;
    QString selected() const { return index() < 0 ? QString() : chosen; }
    void select(const QString &v) { if (v == chosen) return; chosen = v; emit changed(); }
    int index() const;
    QVariantMap facts() const;
    /// [{value: "typed" | "clock" | timer, title}]
    QVariantList sources() const;
    static QStringList fonts() { return fontbook::families(); }
    QString name() const { const auto *p = spec(); return p ? p->name : QString(); }
    void setName(const QString &v) { changeProp([&](PropSpec &p) { p.name = v; }); }
    QString collection() const { const auto *p = spec(); return p ? p->collection : QString(); }
    void setCollection(const QString &v) { if (!v.trimmed().isEmpty()) changeProp([&](PropSpec &p) { p.collection = v.trimmed(); }); }
    QVariantMap transition() const;
    void setTransition(const QVariantMap &m);
    double hidesAfter() const { const auto *p = spec(); return p ? p->autoClearAfter.value_or(0) : 0; }
    void setHidesAfter(double v) { changeProp([v](PropSpec &p) { p.autoClearAfter = v > 0 ? std::optional(qMax(1.0, v)) : std::nullopt; }, QStringLiteral("hides")); }
    bool covers() const { return slide().drawsBackground(); }
    void setCovers(bool v);
    QColor background() const { return slide().background().color(); }
    void setBackground(const QColor &c) { change([&](ProSlide &s) { s.setBackground(ProColor(c)); }, QStringLiteral("background")); }
    bool isStandard() const { return tools && tools->settings->config().timerLook == TimerLook(); }

    /// Changes one thing about the chosen object, by its name in `object`.
    Q_INVOKABLE void set(const QString &what, const QVariant &value);
    /// {fills} | {size} | {smallest} | {largest}, where null takes a limit away.
    Q_INVOKABLE void setFit(const QVariantMap &change);
    Q_INVOKABLE void place(int x, int y);
    Q_INVOKABLE bool isAt(int x, int y) const;
    Q_INVOKABLE static QString placeTitle(int x, int y) { return propArt::title(propArt::Spot{x, y}); }
    /// From the canvas.
    Q_INVOKABLE void moveObject(const QString &object, const QRectF &frame);
    Q_INVOKABLE void addText();
    Q_INVOKABLE void addShape(int shape);
    Q_INVOKABLE void addPicture(const QUrl &file);
    Q_INVOKABLE void replacePicture(const QUrl &file);
    /// 1: in front of the next one.
    Q_INVOKABLE void shift(int by);
    Q_INVOKABLE void removeObject();
    Q_INVOKABLE void startOver();
    Q_INVOKABLE void openInEditor();
signals:
    void changed();
private:
    const PropSpec *spec() const { return tools && !look ? tools->context->workspace()->props.find(id) : nullptr; }
    void changeProp(const std::function<void(PropSpec &)> &f, const QString &what = {}) { if (tools) tools->props().change(id, f, what); }
    void changeLook(const std::function<void(TimerLook &)> &f, const QString &what = {}, const QString &name = QStringLiteral("Change timer look"));
    void change(const std::function<void(ProSlide &)> &f, const QString &what = {});
    void changeObject(const std::function<void(ProElement &)> &f, const QString &what = {});
    void add(const ProElement &e);
    QList<TimerSpec> timers() const { return tools ? tools->context->workspace()->timers.items() : QList<TimerSpec>(); }
    QPointer<LiveTools> tools;
    bool look = false;
    QUuid id;
    QString chosen;
};

/// A macro and its steps.
class MacroEdit : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString macro READ macro WRITE setMacro NOTIFY changed)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    Q_PROPERTY(QString collection READ collection WRITE setCollection NOTIFY changed)
    Q_PROPERTY(QString symbol READ symbol WRITE setSymbol NOTIFY changed)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY changed)
    /// {keyCode, modifiers} or null.
    Q_PROPERTY(QVariant shortcut READ shortcut WRITE setShortcut NOTIFY changed)
    Q_PROPERTY(bool leadsBack READ leadsBack NOTIFY changed)
    /// Rows: kind, title, symbol, fields, extras, problem, summary.
    Q_PROPERTY(amvon::RowList *steps READ stepRows CONSTANT)
public:
    explicit MacroEdit(QObject *parent = nullptr);
    QString macro() const { return id; }
    void setMacro(const QString &v);
    QString name() const { const auto *m = spec(); return m ? m->name : QString(); }
    void setName(const QString &v) { change([&](MacroSpec &m) { m.name = v; }); }
    QString collection() const { const auto *m = spec(); return m ? m->collection : QString(); }
    void setCollection(const QString &v) { if (!v.trimmed().isEmpty()) change([&](MacroSpec &m) { m.collection = v.trimmed(); }); }
    QString symbol() const { const auto *m = spec(); return m ? m->symbol : QString(); }
    void setSymbol(const QString &v) { change([&](MacroSpec &m) { m.symbol = v; }); }
    QColor color() const { const auto *m = spec(); return m ? m->color.color() : QColor(); }
    void setColor(const QColor &v) { change([&](MacroSpec &m) { m.color = ProColor(v); }, QStringLiteral("color")); }
    QVariant shortcut() const;
    void setShortcut(const QVariant &v);
    bool leadsBack() const { return tools && macros::loops(id, tools->context->workspace()->macros.items()); }
    RowList *stepRows() { return &rows; }

    /// [{title, kinds: [{kind, title, symbol, enabled}]}]
    Q_INVOKABLE QVariantList choices() const;
    Q_INVOKABLE void add(int kind);
    /// Changes one of the fields of a step, by its name in `fields` or `extras`.
    Q_INVOKABLE void set(const QString &step, const QString &field, const QVariant &value);
    Q_INVOKABLE void runStep(const QString &step);
    Q_INVOKABLE void shift(const QString &step, int by);
    /// In front of another one, or to the end.
    Q_INVOKABLE void move(const QString &step, const QString &before);
    Q_INVOKABLE void copy(const QString &step);
    Q_INVOKABLE void remove(const QString &step);
    /// Media of the bins for a step: [{title, items: [{value, title}]}]
    Q_INVOKABLE QVariantList bins(bool audio) const;
    Q_INVOKABLE void setMedia(const QString &step, const QString &item);
    Q_INVOKABLE void setMediaFile(const QString &step, const QUrl &file);
    /// Presentations with these words in their name: [{path, title, library}], at most 200.
    Q_INVOKABLE QVariantList presentations(const QString &search) const;
signals:
    void changed();
private:
    struct Step { QString key; Command command; };
    const MacroSpec *spec() const { return tools ? tools->context->workspace()->macros.find(id) : nullptr; }
    void change(const std::function<void(MacroSpec &)> &f, const QString &what = {}) { if (tools) tools->macros().change(id, f, what); }
    void read();
    void write(const QString &what = {});
    void fill();
    QVariantList fields(const Command &c) const;
    QVariantList extras(const Command &c) const;
    int indexOf(const QString &step) const { for (int i = 0; i < steps.size(); ++i) if (steps[i].key == step) return i; return -1; }
    QPointer<LiveTools> tools;
    QString id;
    QList<Step> steps;
    RowList rows;
};

} // namespace amvon
