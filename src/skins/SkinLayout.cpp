#include "skins/SkinLayout.h"

#include <QJsonArray>
#include <QJsonValue>

#include <cmath>

namespace pulse::skins {

namespace {

using namespace Qt::StringLiterals;

const QStringList kZoneNames = {u"display"_s, u"seek"_s, u"levels"_s, u"controls"_s};

/// Reads the optional whole number @p key of @p object in [@p min, @p max].
bool readInt(const QJsonObject& object, QLatin1StringView key, int min, int max, int& out,
             QString& error) {
    const QJsonValue value = object.value(key);
    if (value.isUndefined()) {
        return true;
    }
    const double number = value.toDouble();
    if (!value.isDouble() || number != std::floor(number) || number < min || number > max) {
        error = QStringLiteral("layout.player.%1: expected a whole number from %2 to %3")
                    .arg(key)
                    .arg(min)
                    .arg(max);
        return false;
    }
    out = static_cast<int>(number);
    return true;
}

/// Reads the optional choice @p key of @p object, one of @p allowed.
bool readChoice(const QJsonObject& object, QLatin1StringView key, const QStringList& allowed,
                QString& out, QString& error) {
    const QJsonValue value = object.value(key);
    if (value.isUndefined()) {
        return true;
    }
    if (!value.isString() || !allowed.contains(value.toString())) {
        error = QStringLiteral("layout.player.%1: expected %2")
                    .arg(key, "\"" + allowed.join(u"\" or \""_s) + "\"");
        return false;
    }
    out = value.toString();
    return true;
}

bool readZones(const QJsonObject& object, QStringList& out, QString& error) {
    const QJsonValue value = object.value("zones"_L1);
    if (value.isUndefined()) {
        return true;
    }
    const QString allowed = "\"" + kZoneNames.join(u"\", \""_s) + "\"";
    if (!value.isArray()) {
        error = QStringLiteral("layout.player.zones: expected an array of %1").arg(allowed);
        return false;
    }
    QStringList zones;
    for (const QJsonValue& item : value.toArray()) {
        const QString name = item.toString();
        if (!item.isString() || !kZoneNames.contains(name)) {
            error = QStringLiteral("layout.player.zones: expected only %1").arg(allowed);
            return false;
        }
        if (zones.contains(name)) {
            error = QStringLiteral("layout.player.zones: \"%1\" appears twice").arg(name);
            return false;
        }
        zones.push_back(name);
    }
    // The player must stay usable: its display and its buttons cannot be left out.
    for (const QString& required : {u"display"_s, u"controls"_s}) {
        if (!zones.contains(required)) {
            error = QStringLiteral("layout.player.zones: \"%1\" is required").arg(required);
            return false;
        }
    }
    out = zones;
    return true;
}

} // namespace

bool parsePlayerLayout(const QJsonObject& manifest, PlayerLayout& layout, QString& error) {
    const QJsonValue block = manifest.value("layout"_L1);
    if (block.isUndefined()) {
        return true;
    }
    if (!block.isObject()) {
        error = u"layout: expected an object"_s;
        return false;
    }
    const QJsonValue playerValue = block.toObject().value("player"_L1);
    if (playerValue.isUndefined()) {
        return true;
    }
    if (!playerValue.isObject()) {
        error = u"layout.player: expected an object"_s;
        return false;
    }
    const QJsonObject player = playerValue.toObject();

    PlayerLayout result;
    if (!readZones(player, result.zones, error) ||
        !readChoice(player, "clock"_L1, {u"left"_s, u"right"_s}, result.clock, error) ||
        !readInt(player, "displayHeight"_L1, kMinDisplayHeight, kMaxDisplayHeight,
                 result.displayHeight, error) ||
        !readChoice(player, "volumeBalance"_L1, {u"side"_s, u"stacked"_s}, result.volumeBalance,
                    error) ||
        !readChoice(player, "buttons"_L1, {u"split"_s, u"stacked"_s}, result.buttons, error) ||
        !readInt(player, "margin"_L1, kMinPlayerMargin, kMaxPlayerMargin, result.margin, error)) {
        return false;
    }
    layout = result;
    return true;
}

} // namespace pulse::skins
