#pragma once
#include <QDateTime>
#include <QLocale>
#include <optional>

namespace amvon {

/// Dates and times as the pages show them: English words, in the order and with the clock this computer uses.
struct DateWords {
    enum class Order { DayFirst, MonthFirst, YearFirst };
    Order order = Order::DayFirst;
    QChar between = u'.';
    bool is24 = true;
    /// 1 = Sunday … 7 = Saturday.
    int firstDay = 2;
    static DateWords of(const QLocale &l);
    static DateWords here() { return of(QLocale::system()); }

    static QString weekday(int day, bool isShort = false);
    /// Seconds are left out when there are none.
    QString time(const QTime &t) const;
    QString day(const QDate &d) const;
    QString moment(const QDateTime &t) const { return day(t.date()) + QStringLiteral(" at ") + time(t.time()); }
    /// "Today, 10:00", "Mon, 8 Jun, 10:00".
    QString coming(const QDateTime &t, const QDate &today) const;

    // A field to type in: 05.06.2026 10:00:00, without the date if `showsDay` is false.
    QString write(const QDateTime &t, bool showsDay) const;
    /// What is left out stays as in `base`.
    std::optional<QDateTime> read(const QString &text, const QDateTime &base, bool showsDay) const;
    struct Step { QDateTime time; int start = 0, length = 0; /*!< the part of the new text that was changed */ };
    /// One more or less of the part the cursor is in, as with the arrow keys.
    Step step(const QDateTime &t, bool showsDay, int cursor, int by) const;
private:
    enum class Part { Day, Month, Year, Hour, Minute, Second, Half };
    QList<Part> parts(bool showsDay) const;
};

} // namespace amvon
