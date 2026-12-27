#pragma once
#include <QImage>
#include <QString>

namespace amvon {
/// Pictures Qt cannot read itself, such as HEIC from phones, by what the system knows. Upright, at most `most` pixels wide or high. Empty when it does not know them either.
QImage systemPicture(const QString &path, int most);
}
