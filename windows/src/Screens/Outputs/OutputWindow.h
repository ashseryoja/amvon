#pragma once
#include "OutputSurface.h"
#include "Presenter.h"
#include <QQuickWindow>

namespace amvon {

/// The window of one output: it covers a display or a part of it, or is a plain window that others can record or share.
/// It is made once and rests while the output is off, so that turning it on again takes no longer than drawing the picture.
class OutputWindow : public QQuickWindow {
public:
    explicit OutputWindow(const OutputPlan::Item &item);
    ~OutputWindow() override;
    void open(const OutputPlan::Item &item, bool takesKeys, const OutputEvents &events);
    void update(const OutputPlan::Item &item);
    void rest();
    bool isResting() const { return !surface; }
    OutputSurface *output() const { return surface; }
    const OutputPlan::Item &item() const { return now; }
protected:
    void keyPressEvent(QKeyEvent *e) override;
    bool event(QEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    bool nativeEvent(const QByteArray &type, void *message, qintptr *result) override;
private:
    void order();
    void fit();
    void remember();
    QString memory() const { return QStringLiteral("OutputWindows/%1 %2").arg(text(now.key.screen)).arg(now.key.output); }
    bool covers() const { return now.place.kind == OutputPlan::Place::Kind::Display; }
    OutputPlan::Item now;
    OutputEvents events;
    OutputSurface *surface = nullptr;
    std::optional<QRect> pixels;
    bool isRevealed = true;
};

/// Real windows and real signals.
class SystemPresenter : public OutputPresenter {
public:
    SystemPresenter();
    ~SystemPresenter() override;
    std::unique_ptr<ShownOutput> present(const OutputPlan::Item &item, bool takesKeys, const OutputEvents &events) override;
    void label(const QList<DisplayInfo> &displays) override;
private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace amvon
