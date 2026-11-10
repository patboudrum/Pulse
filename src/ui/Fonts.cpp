#include "ui/Fonts.h"

#include <QDebug>
#include <QFontDatabase>

namespace pulse::ui {

QStringList bundledFontFiles() {
    const QString dir = QStringLiteral(":/qt/qml/Pulse/Ui/fonts/");
    return {
        dir + QStringLiteral("inter/Inter-Regular.ttf"),
        dir + QStringLiteral("inter/Inter-SemiBold.ttf"),
        dir + QStringLiteral("jetbrains-mono/JetBrainsMono-Medium.ttf"),
        dir + QStringLiteral("jetbrains-mono/JetBrainsMono-Bold.ttf"),
    };
}

int registerBundledFonts() {
    int failures = 0;
    for (const QString& file : bundledFontFiles()) {
        if (QFontDatabase::addApplicationFont(file) < 0) {
            qWarning() << "Fonts: cannot load" << file << "- the system font is used instead";
            ++failures;
        }
    }
    return failures;
}

} // namespace pulse::ui
