#pragma once
#include <QBitArray>
#include <QQuickPaintedItem>

namespace amvon {

/// Words as a square of light and dark that phones read with their camera (QR code, model 2, correction level M, plain bytes).
struct QrSquare {
    int size = 0;
    QBitArray dark;
    bool at(int x, int y) const { return x >= 0 && y >= 0 && x < size && y < size && dark.testBit(y * size + x); }
    /// Empty when there are more than 213 bytes: an address is far shorter.
    static QrSquare of(const QByteArray &text);
};

class QrCode : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
public:
    explicit QrCode(QQuickItem *parent = nullptr) : QQuickPaintedItem(parent) {}
    const QString &text() const { return words; }
    void setText(const QString &v) { if (v == words) return; words = v; square = QrSquare::of(v.toUtf8()); emit textChanged(); update(); }
    void paint(QPainter *p) override;
signals:
    void textChanged();
private:
    QString words;
    QrSquare square;
};

} // namespace amvon
