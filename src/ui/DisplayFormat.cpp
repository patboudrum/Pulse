#include "ui/DisplayFormat.h"

#include <QLocale>

#include <cmath>

namespace pulse::ui {

namespace {

/// Whole seconds >= 0 from a possibly invalid floating-point value.
long long sanitize(double seconds, bool roundUp) {
    if (!std::isfinite(seconds) || seconds <= 0.0) {
        return 0;
    }
    // Beyond ~31 years the text would be meaningless anyway; this also keeps the cast defined.
    constexpr double kLimit = 1.0e9;
    seconds = std::fmin(seconds, kLimit);
    return static_cast<long long>(roundUp ? std::ceil(seconds) : std::floor(seconds));
}

QString hms(long long total) {
    const long long hours = total / 3600;
    const long long minutes = (total / 60) % 60;
    const long long seconds = total % 60;
    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours)
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(seconds, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(seconds, 2, 10, QLatin1Char('0'));
}

} // namespace

QString DisplayFormat::clock(double position, double duration, bool remaining) {
    if (!remaining) {
        return hms(sanitize(position, false));
    }
    if (!std::isfinite(duration) || duration <= 0.0) {
        return QStringLiteral("--:--");
    }
    const double left = std::fmax(0.0, duration - (std::isfinite(position) ? position : 0.0));
    return QLatin1Char('-') + hms(sanitize(left, true));
}

QString DisplayFormat::kilohertz(int hertz) {
    if (hertz <= 0) {
        return {};
    }
    // The C locale: a dot and no digit grouping, whatever the user's regional settings.
    QString text = QLocale::c().toString(hertz / 1000.0, 'f', 3);
    while (text.endsWith(QLatin1Char('0'))) {
        text.chop(1);
    }
    if (text.endsWith(QLatin1Char('.'))) {
        text.chop(1);
    }
    return text;
}

} // namespace pulse::ui
