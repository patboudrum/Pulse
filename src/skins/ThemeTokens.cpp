#include "skins/ThemeTokens.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>

#include <QLatin1StringView>

#include <algorithm>
#include <cmath>

namespace pulse::skins {

namespace {

using namespace Qt::StringLiterals;

struct ColorSpec {
    QLatin1StringView key;
    QColor ThemeTokens::* member;
};

struct IntSpec {
    QLatin1StringView key;
    int ThemeTokens::* member;
    int min;
    int max;
};

struct StringSpec {
    QLatin1StringView key;
    QString ThemeTokens::* member;
};

constexpr ColorSpec kColors[] = {
    {"glassTint"_L1, &ThemeTokens::glassTint},
    {"solidTint"_L1, &ThemeTokens::solidTint},
    {"border"_L1, &ThemeTokens::border},
    {"text"_L1, &ThemeTokens::text},
    {"textMuted"_L1, &ThemeTokens::textMuted},
    {"hover"_L1, &ThemeTokens::hover},
    {"pressed"_L1, &ThemeTokens::pressed},
    {"danger"_L1, &ThemeTokens::danger},
    {"focusRing"_L1, &ThemeTokens::focusRing},
    {"accent"_L1, &ThemeTokens::accent},
    {"spectrumStart"_L1, &ThemeTokens::spectrumStart},
    {"spectrumEnd"_L1, &ThemeTokens::spectrumEnd},
    {"shadowColor"_L1, &ThemeTokens::shadowColor},
    {"insetTint"_L1, &ThemeTokens::insetTint},
};

constexpr IntSpec kMetrics[] = {
    {"cornerRadius"_L1, &ThemeTokens::cornerRadius, 0, 32},
    {"titleBarHeight"_L1, &ThemeTokens::titleBarHeight, 20, 64},
    {"resizeGrip"_L1, &ThemeTokens::resizeGrip, 2, 16},
    {"animationMs"_L1, &ThemeTokens::animationMs, 0, 1000},
    {"shadowBlur"_L1, &ThemeTokens::shadowBlur, 0, 64},
    {"shadowOffsetY"_L1, &ThemeTokens::shadowOffsetY, -32, 32},
};

constexpr StringSpec kFonts[] = {
    {"fontFamily"_L1, &ThemeTokens::fontFamily},
    {"fontFamilyDigital"_L1, &ThemeTokens::fontFamilyDigital},
};

constexpr int kMaxFontNameLength = 100;

bool isHex(QStringView digits) {
    for (const QChar c : digits) {
        if (!((c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'f') || (c >= u'A' && c <= u'F'))) {
            return false;
        }
    }
    return true;
}

/// Reads the optional object @p name of @p parent. Returns false (and sets @p error) on a type
/// mismatch.
bool readGroup(const QJsonObject& parent, QLatin1StringView name, QJsonObject& out,
               QString& error) {
    const QJsonValue value = parent.value(name);
    if (value.isUndefined()) {
        return true; // absent group: every token keeps its default
    }
    if (!value.isObject()) {
        error = QStringLiteral("%1: expected an object").arg(name);
        return false;
    }
    out = value.toObject();
    return true;
}

bool readColors(const QJsonObject& group, ThemeTokens& tokens, QString& error) {
    for (const ColorSpec& spec : kColors) {
        const QJsonValue value = group.value(spec.key);
        if (value.isUndefined()) {
            continue;
        }
        const auto color = value.isString() ? parseColor(value.toString()) : std::nullopt;
        if (!color) {
            error =
                QStringLiteral("tokens.colors.%1: invalid colour (expected \"#RGB\", \"#RRGGBB\" "
                               "or \"#RRGGBBAA\")")
                    .arg(spec.key);
            return false;
        }
        tokens.*(spec.member) = *color;
    }
    return true;
}

bool readMetrics(const QJsonObject& group, ThemeTokens& tokens, QString& error) {
    for (const IntSpec& spec : kMetrics) {
        const QJsonValue value = group.value(spec.key);
        if (value.isUndefined()) {
            continue;
        }
        const double number = value.toDouble(std::nan(""));
        if (!value.isDouble() || number != std::floor(number)) {
            error = QStringLiteral("tokens.metrics.%1: expected an integer").arg(spec.key);
            return false;
        }
        if (number < spec.min || number > spec.max) {
            error = QStringLiteral("tokens.metrics.%1: %2 is out of range [%3, %4]")
                        .arg(spec.key)
                        .arg(number)
                        .arg(spec.min)
                        .arg(spec.max);
            return false;
        }
        tokens.*(spec.member) = static_cast<int>(number);
    }
    return true;
}

bool readFonts(const QJsonObject& group, ThemeTokens& tokens, QString& error) {
    for (const StringSpec& spec : kFonts) {
        const QJsonValue value = group.value(spec.key);
        if (value.isUndefined()) {
            continue;
        }
        const QString family = value.toString().trimmed();
        if (!value.isString() || family.isEmpty() || family.size() > kMaxFontNameLength) {
            error = QStringLiteral("tokens.fonts.%1: expected a non-empty font family name")
                        .arg(spec.key);
            return false;
        }
        tokens.*(spec.member) = family;
    }
    return true;
}

} // namespace

std::optional<QColor> parseColor(QStringView text) {
    if (!text.startsWith(u'#')) {
        return std::nullopt;
    }
    const QStringView digits = text.mid(1);
    if (!isHex(digits)) {
        return std::nullopt;
    }
    const auto byteAt = [&digits](qsizetype index, qsizetype length) {
        const int value = digits.mid(index, length).toInt(nullptr, 16);
        return length == 1 ? value * 17 : value; // "#abc" is "#aabbcc"
    };
    switch (digits.size()) {
    case 3:
        return QColor(byteAt(0, 1), byteAt(1, 1), byteAt(2, 1));
    case 6:
        return QColor(byteAt(0, 2), byteAt(2, 2), byteAt(4, 2));
    case 8:
        return QColor(byteAt(0, 2), byteAt(2, 2), byteAt(4, 2), byteAt(6, 2));
    default:
        return std::nullopt;
    }
}

ParsedTheme parseTheme(const QByteArray& json) {
    using namespace Qt::StringLiterals;
    ParsedTheme result;

    const auto fail = [&result](const QString& message) {
        result.tokens = ThemeTokens{}; // never expose a half-applied theme
        result.error = message;
        return result;
    };

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return fail(QStringLiteral("invalid JSON: %1 (offset %2)")
                        .arg(parseError.errorString())
                        .arg(parseError.offset));
    }
    if (!document.isObject()) {
        return fail(QStringLiteral("the document root must be an object"));
    }
    const QJsonObject root = document.object();

    const QJsonValue version = root.value("schemaVersion"_L1);
    if (!version.isDouble() || version.toInt(-1) != kThemeSchemaVersion) {
        return fail(QStringLiteral("unsupported or missing schemaVersion (expected %1)")
                        .arg(kThemeSchemaVersion));
    }

    result.name = root.value("name"_L1).toString().trimmed();

    const QJsonValue tokensValue = root.value("tokens"_L1);
    if (!tokensValue.isObject()) {
        return fail(QStringLiteral("tokens: missing or not an object"));
    }
    const QJsonObject tokensObject = tokensValue.toObject();

    ThemeTokens tokens;
    QString error;
    QJsonObject colors;
    QJsonObject metrics;
    QJsonObject fonts;
    if (!readGroup(tokensObject, "colors"_L1, colors, error) ||
        !readGroup(tokensObject, "metrics"_L1, metrics, error) ||
        !readGroup(tokensObject, "fonts"_L1, fonts, error) || !readColors(colors, tokens, error) ||
        !readMetrics(metrics, tokens, error) || !readFonts(fonts, tokens, error)) {
        return fail(error);
    }

    result.tokens = tokens;
    return result;
}

namespace {

QColor over(const QColor& top, const QColor& below) {
    const double a = top.alphaF();
    return QColor::fromRgbF(top.redF() * a + below.redF() * (1.0 - a),
                            top.greenF() * a + below.greenF() * (1.0 - a),
                            top.blueF() * a + below.blueF() * (1.0 - a));
}

double relativeLuminance(const QColor& c) {
    const auto linear = [](double v) {
        return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
}

} // namespace

double contrastRatio(const QColor& foreground, const QColor& background, const QColor& backdrop) {
    const QColor ground = over(background, over(backdrop, Qt::black));
    const double a = relativeLuminance(over(foreground, ground));
    const double b = relativeLuminance(ground);
    return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
}

} // namespace pulse::skins
