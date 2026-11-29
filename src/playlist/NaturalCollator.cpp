#include "playlist/NaturalCollator.h"

#include <QLocale>

namespace pulse::playlist {

QCollator naturalCollator() {
    QLocale locale; // the user's locale
    if (locale.language() == QLocale::C) {
        locale = QLocale(QLocale::English);
    }
    QCollator collator(locale);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);
    return collator;
}

} // namespace pulse::playlist
