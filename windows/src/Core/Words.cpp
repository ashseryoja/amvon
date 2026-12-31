#include "Words.h"
#include <algorithm>
#include <cmath>

namespace amvon {

bool SearchText::matchesFolded(const QString &s) const { return std::all_of(list.cbegin(), list.cend(), [&](const QString &w) { return s.contains(w); }); }
QString SearchText::fold(const QString &s)
{
    QString out;
    out.reserve(s.size());
    bool gap = false;
    // Decomposed, an accent is a letter of its own that can be left out. ß and the like become what they are typed as.
    const QString d = s.normalized(QString::NormalizationForm_KD).toCaseFolded();
    for (const QChar c : d) {
        if (c.isMark()) continue;
        if (c.isLetterOrNumber() || c.isSurrogate()) { if (gap && !out.isEmpty()) out += u' '; gap = false; out += c; }
        else if (c != u'\'' && c != u'’' && c != u'ʼ') gap = true;
    }
    return out;
}

QString numbers::text(double v, int decimals)
{
    if (!std::isfinite(v)) return {};
    QString s = QString::number(v, 'f', decimals);
    if (decimals > 0) { while (s.endsWith(u'0')) s.chop(1); if (s.endsWith(u'.')) s.chop(1); }
    return s == QStringLiteral("-0") ? QStringLiteral("0") : s;
}

QString freeName(const QString &base, const QStringList &used)
{
    QString n = base;
    for (int i = 2; used.contains(n); ++i) n = base + u' ' + QString::number(i);
    return n;
}

} // namespace amvon
