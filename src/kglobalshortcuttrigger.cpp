/*
    SPDX-FileCopyrightText: 2026 Jakob Petsovits <jpetso@petsovits.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "kglobalshortcuttrigger.h"

#include <QMetaEnum>
#include <QtAssert>

#include <expected>
#include <variant>

using namespace Qt::StringLiterals;
using namespace KGlobalShortcutTriggerTypes;

static const QString TouchpadSwipeString = "TouchpadSwipe"_L1;
static const QString TouchpadPinchString = "TouchpadPinch"_L1;
static const QString TouchscreenSwipeString = "TouchscreenSwipe"_L1;
static const QString TouchscreenPinchString = "TouchscreenPinch"_L1;
static const QString LineShapeString = "LineShape"_L1;

namespace
{
QString combineTypeAndParamStrings(const QString &triggerType, const QString &triggerParamString)
{
    if (triggerType.isEmpty() && triggerParamString.isEmpty()) {
        return QString();
    }
    QString combined = triggerType;
    combined.reserve(triggerType.size() + 1 + triggerParamString.size());
    combined += "@"_L1;
    combined += triggerParamString;
    return combined;
}

template<class Variant>
std::pair<QString, QString> serializeParams(const Variant &trigger);

using TriggerVariant = std::variant<TouchpadSwipeGesture, //
                                    TouchpadPinchGesture,
                                    TouchscreenSwipeGesture,
                                    TouchscreenPinchGesture,
                                    LineShapeGesture>;
enum class NoTriggerVariant {
    Uninitialized, // have not yet tried to deserialize
    Unparseable, // have tried to deserialize and failed
};
using MaybeTriggerVariant = std::expected<TriggerVariant, NoTriggerVariant>;
} // namespace

class KGlobalShortcutTriggerPrivate
{
public:
    QString serialized; // triggerType + delimiter character + triggerParamString
    int serializedTriggerTypeLength;
    MaybeTriggerVariant variant;

public:
    template<class Variant>
    KGlobalShortcutTriggerPrivate(const QString &serialized, int serializedTriggerTypeLength, Variant &&trigger)
        : serialized(serialized)
        , serializedTriggerTypeLength(serializedTriggerTypeLength)
        , variant(trigger)
    {
    }

    template<class Variant>
    KGlobalShortcutTriggerPrivate(Variant &&trigger)
        : variant(trigger)
    {
        const auto triggerTypeAndParams = serializeParams(trigger);
        serializedTriggerTypeLength = triggerTypeAndParams.first.size();
        serialized = combineTypeAndParamStrings(triggerTypeAndParams.first, triggerTypeAndParams.second);
    }

    QStringView paramStringView() const
    {
        // return the part after the type/params delimiter
        return serializedTriggerTypeLength < serialized.size() ? QStringView(serialized).sliced(serializedTriggerTypeLength + 1) : QStringView();
    }

    void deserialize();
};

//
// KGlobalShortcutTrigger

KGlobalShortcutTrigger::KGlobalShortcutTrigger()
    : d(std::make_unique<KGlobalShortcutTriggerPrivate>(QString(), 0, std::unexpected(NoTriggerVariant::Unparseable)))
{
}

KGlobalShortcutTrigger::KGlobalShortcutTrigger(const QString &triggerType, const QString &triggerParamString)
    : d(std::make_unique<KGlobalShortcutTriggerPrivate>(combineTypeAndParamStrings(triggerType, triggerParamString),
                                                        triggerType.size(),
                                                        std::unexpected(NoTriggerVariant::Uninitialized)))
{
    // variant parsing will happen later in KGlobalShortcutTriggerPrivate::deserialize()
}

KGlobalShortcutTrigger::~KGlobalShortcutTrigger()
{
}

KGlobalShortcutTrigger::KGlobalShortcutTrigger(const KGlobalShortcutTrigger &rhs)
    : d(std::make_unique<KGlobalShortcutTriggerPrivate>(rhs.d->serialized, rhs.d->serializedTriggerTypeLength, rhs.d->variant))
{
}

KGlobalShortcutTrigger::KGlobalShortcutTrigger(const QString &triggerId)
    : d(std::make_unique<KGlobalShortcutTriggerPrivate>(triggerId, std::max(triggerId.indexOf("@"_L1), 0ll), std::unexpected(NoTriggerVariant::Uninitialized)))
{
}

KGlobalShortcutTrigger &KGlobalShortcutTrigger::operator=(const KGlobalShortcutTrigger &rhs)
{
    KGlobalShortcutTrigger tmp(rhs);
    d = std::move(tmp.d);
    return *this;
}

bool KGlobalShortcutTrigger::isEmpty() const
{
    return d->serializedTriggerTypeLength == 0;
}

QString KGlobalShortcutTrigger::type() const
{
    return d->serialized.first(d->serializedTriggerTypeLength);
}

QString KGlobalShortcutTrigger::paramString() const
{
    return d->paramStringView().toString();
}

QString KGlobalShortcutTrigger::toString() const
{
    return d->serialized;
}

KGlobalShortcutTrigger KGlobalShortcutTrigger::fromString(const QString &triggerString)
{
    return KGlobalShortcutTrigger(triggerString);
}

bool KGlobalShortcutTrigger::isKnownTriggerType() const
{
    d->deserialize();
    return d->variant.has_value();
}

bool KGlobalShortcutTrigger::operator==(const KGlobalShortcutTrigger &rhs) const
{
    return d->serialized == rhs.d->serialized;
}

bool KGlobalShortcutTrigger::conflictsWith(const KGlobalShortcutTrigger &other) const
{
    return !isEmpty() && !other.isEmpty() && *this == other;
}

KGlobalShortcutTrigger::KGlobalShortcutTrigger(const TouchpadSwipeGesture &sc)
    : d(new KGlobalShortcutTriggerPrivate(sc))
{
}

KGlobalShortcutTrigger::KGlobalShortcutTrigger(const TouchpadPinchGesture &sc)
    : d(new KGlobalShortcutTriggerPrivate(sc))
{
}

KGlobalShortcutTrigger::KGlobalShortcutTrigger(const TouchscreenSwipeGesture &sc)
    : d(new KGlobalShortcutTriggerPrivate(sc))
{
}

KGlobalShortcutTrigger::KGlobalShortcutTrigger(const TouchscreenPinchGesture &sc)
    : d(new KGlobalShortcutTriggerPrivate(sc))
{
}

KGlobalShortcutTrigger::KGlobalShortcutTrigger(const LineShapeGesture &sc)
    : d(new KGlobalShortcutTriggerPrivate(sc))
{
}

const TouchpadSwipeGesture *KGlobalShortcutTrigger::asTouchpadSwipeGesture() const
{
    d->deserialize();
    return d->variant.has_value() ? std::get_if<TouchpadSwipeGesture>(&d->variant.value()) : nullptr;
}

const TouchpadPinchGesture *KGlobalShortcutTrigger::asTouchpadPinchGesture() const
{
    d->deserialize();
    return d->variant.has_value() ? std::get_if<TouchpadPinchGesture>(&d->variant.value()) : nullptr;
}

const TouchscreenSwipeGesture *KGlobalShortcutTrigger::asTouchscreenSwipeGesture() const
{
    d->deserialize();
    return d->variant.has_value() ? std::get_if<TouchscreenSwipeGesture>(&d->variant.value()) : nullptr;
}

const TouchscreenPinchGesture *KGlobalShortcutTrigger::asTouchscreenPinchGesture() const
{
    d->deserialize();
    return d->variant.has_value() ? std::get_if<TouchscreenPinchGesture>(&d->variant.value()) : nullptr;
}

const LineShapeGesture *KGlobalShortcutTrigger::asLineShapeGesture() const
{
    d->deserialize();
    return d->variant.has_value() ? std::get_if<LineShapeGesture>(&d->variant.value()) : nullptr;
}

namespace
{
template<>
std::pair<QString, QString> serializeParams(const TouchpadSwipeGesture &g)
{
    auto directionStr = QString::fromLatin1(QMetaEnum::fromType<SwipeDirection>().valueToKey(static_cast<quint64>(g.direction)));
    return {TouchpadSwipeString, QString::number(g.fingerCount) % ":"_L1 % directionStr};
}

template<>
std::pair<QString, QString> serializeParams(const TouchscreenSwipeGesture &g)
{
    auto directionStr = QString::fromLatin1(QMetaEnum::fromType<SwipeDirection>().valueToKey(static_cast<quint64>(g.direction)));
    return {TouchscreenSwipeString, QString::number(g.fingerCount) % ":"_L1 % directionStr};
}

template<typename SwipeGestureClass>
static MaybeTriggerVariant parseSwipeGestureParams(const QStringView &serializedParams)
{
    QList<QStringView> params = serializedParams.tokenize(u':').toContainer();
    if (params.size() < 2) {
        return std::unexpected(NoTriggerVariant::Unparseable);
    }

    bool ok = false;
    int fingerCount = params[0].toInt(&ok);
    if (!ok) {
        return std::unexpected(NoTriggerVariant::Unparseable);
    }

    ok = false;
    auto direction = static_cast<SwipeDirection>(QMetaEnum::fromType<SwipeDirection>().keyToValue(params[1].toLatin1().data(), &ok));
    if (!ok) {
        return std::unexpected(NoTriggerVariant::Unparseable);
    }

    return {SwipeGestureClass{
        .fingerCount = fingerCount,
        .direction = direction,
    }};
}

template<>
std::pair<QString, QString> serializeParams(const TouchpadPinchGesture &g)
{
    auto direction = QString::fromLatin1(QMetaEnum::fromType<PinchDirection>().valueToKey(static_cast<quint64>(g.direction)));
    return {TouchpadPinchString, QString::number(g.fingerCount) % ":"_L1 % direction};
}

template<>
std::pair<QString, QString> serializeParams(const TouchscreenPinchGesture &g)
{
    auto direction = QString::fromLatin1(QMetaEnum::fromType<PinchDirection>().valueToKey(static_cast<quint64>(g.direction)));
    return {TouchscreenPinchString, QString::number(g.fingerCount) % ":"_L1 % direction};
}

template<typename PinchGestureClass>
static MaybeTriggerVariant parsePinchGestureParams(const QStringView &serializedParams)
{
    QList<QStringView> params = serializedParams.tokenize(u':').toContainer();
    if (params.size() < 2) {
        return std::unexpected(NoTriggerVariant::Unparseable);
    }

    bool ok = false;
    int fingerCount = params[0].toInt(&ok);
    if (!ok) {
        return std::unexpected(NoTriggerVariant::Unparseable);
    }

    ok = false;
    auto direction = static_cast<PinchDirection>(QMetaEnum::fromType<PinchDirection>().keyToValue(params[1].toLatin1().data(), &ok));
    if (!ok) {
        return std::unexpected(NoTriggerVariant::Unparseable);
    }

    return {PinchGestureClass{
        .fingerCount = fingerCount,
        .direction = direction,
    }};
}

template<>
QPair<QString, QString> serializeParams(const LineShapeGesture &g)
{
    QString serialized;
    serialized.reserve(g.points.size() * 5); // at least one char each for x, y, point delim, 2 parentheses
    for (const QPointF &p : g.points) {
        serialized += '('_L1 % QString::number(p.x()) % ';'_L1 % QString::number(p.y()) % ')'_L1;
    }
    return {LineShapeString, serialized};
}

static MaybeTriggerVariant parseLineShapeParams(const QStringView &serialized)
{
    // e.g. "(x1;y1)(x2;y2)(x3;y3)"
    QList<QPointF> points;
    bool okX = false;
    bool okY = false;

    if (serialized.size() < 2 || serialized[0] != '('_L1 || serialized[serialized.size() - 1] != ')'_L1) {
        return std::unexpected(NoTriggerVariant::Unparseable);
    }

    for (const QStringView &pointString : serialized.sliced(1, serialized.size() - 2).tokenize(")("_L1)) {
        QList<QStringView> numStrings = pointString.split(';'_L1);
        if (numStrings.size() != 2) { // x, y
            return std::unexpected(NoTriggerVariant::Unparseable);
        }
        qreal x = numStrings[0].toDouble(&okX);
        qreal y = numStrings[1].toDouble(&okY);
        if (!okX || !okY) {
            return std::unexpected(NoTriggerVariant::Unparseable);
        }
        points.emplaceBack(x, y);
    }

    if (points.size() < 2) { // need at least source and destination points
        return std::unexpected(NoTriggerVariant::Unparseable);
    }
    return {LineShapeGesture{.points = points}};
}
} // namespace

void KGlobalShortcutTriggerPrivate::deserialize()
{
    if (variant != std::unexpected(NoTriggerVariant::Uninitialized)) {
        return;
    }

    if (serialized.isEmpty()) {
        variant = std::unexpected(NoTriggerVariant::Unparseable);
        return;
    }

    auto triggerType = QStringView(serialized).first(serializedTriggerTypeLength);

    if (triggerType == TouchpadSwipeString) {
        variant = parseSwipeGestureParams<TouchpadSwipeGesture>(paramStringView());
    } else if (triggerType == TouchpadPinchString) {
        variant = parsePinchGestureParams<TouchpadPinchGesture>(paramStringView());
    } else if (triggerType == TouchscreenSwipeString) {
        variant = parseSwipeGestureParams<TouchscreenSwipeGesture>(paramStringView());
    } else if (triggerType == TouchscreenPinchString) {
        variant = parsePinchGestureParams<TouchscreenPinchGesture>(paramStringView());
    } else if (triggerType == LineShapeString) {
        variant = parseLineShapeParams(paramStringView());
    } else {
        variant = std::unexpected(NoTriggerVariant::Unparseable);
    }
    // TODO: support more gesture types (incl. touchscreen pinch, hold gestures, screen edge gestures, line shape gestures)
}

#include "moc_kglobalshortcuttrigger.cpp"
