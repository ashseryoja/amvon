#include "ArmenianSpelling.h"

using namespace Qt::StringLiterals;

namespace amvon {

namespace {
bool isConsonant(QChar c) { return QStringView(u"բգդզթժլխծկհձղճմնշչպջռսվտրցփքֆ").contains(c); }
bool isVowel(QChar c) { return QStringView(u"աեէըիոօ").contains(c); }
}
QString armenian::fold(QStringView w)
{
    QString o;
    o.reserve(w.size() + 2);
    qsizetype i = 0;
    while (i < w.size()) {
        const QChar a = w[i], next = i + 1 < w.size() ? w[i + 1] : QChar(), after = i + 2 < w.size() ? w[i + 2] : QChar();
        int used = 2;
        if (a == u'ե' && (next == u'ւ' || next == u'վ')) o += u'և';
        else if (a == u'ե' && next == u'ա') o += u"յա";
        else if (a == u'ե' && next == u'օ') o += u"յո";
        else if (a == u'ա' && next == u'ւ') o += u"ավ";
        else if (a == u'ի' && next == u'ւ') o += after.isNull() || isVowel(after) || o.endsWith(u"հով") ? u"իվ"_s : u"յու"_s;
        else if (a == u'ո' && next == u'ւ') { if (!after.isNull() && after != u'ը' && isVowel(after) && !o.isEmpty() && isConsonant(o.back())) o += u'վ'; else o += u"ու"; }
        else if (a == u'ո' && next == u'յ') o += !after.isNull() && isConsonant(after) ? u"ույ"_s : u"ոյ"_s;
        else {
            used = 1;
            if (a == u'ւ') o += u'վ'; else if (a == u'է') o += u'ե'; else if (a == u'օ') o += i == 0 ? u'օ' : u'ո'; else o += a;
        }
        i += used;
    }
    if (o.startsWith(u'յ')) o[0] = u'հ'; // Յիսուս = Հիսուս
    if (o.size() > 3 && o.endsWith(u'յ') && (o[o.size() - 2] == u'ա' || o[o.size() - 2] == u'ո')) o.chop(1); // ծառայ = ծառա
    return o;
}
QStringList armenian::beginnings(const QString &word)
{
    QStringList out{fold(word)};
    static const QList<std::pair<QString, int>> tails{{u"ա"_s, 1}, {u"ն"_s, 1}, {u"ւ"_s, 0}, {u"ւն"_s, 1}, {u"ւա"_s, 1}};
    for (const auto &[tail, extra] : tails) {
        const QString f = fold(QString(word + tail)).chopped(extra);
        if (f.isEmpty()) continue;
        bool known = false;
        for (const auto &x : out) known = known || f.startsWith(x);
        if (!known) out.append(f);
    }
    return out;
}

} // namespace amvon
