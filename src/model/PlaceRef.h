#pragma once

#include <string>

// об'єкт редактора, який можна перенести на інший (Move to)
enum class PlaceKind { None, Robot, Spawn, Waypoint };

struct PlaceRef {
    PlaceKind kind = PlaceKind::None;
    int index = -1; // номер точки маршруту (з нуля), лише для Waypoint

    bool valid() const { return kind != PlaceKind::None; }
    bool operator==(const PlaceRef& other) const {
        return kind == other.kind && (kind != PlaceKind::Waypoint || index == other.index);
    }
    bool operator!=(const PlaceRef& other) const { return !(*this == other); }
};

// курс мають робот і спавн
inline bool placeHasHeading(const PlaceRef& place) {
    return place.kind == PlaceKind::Robot || place.kind == PlaceKind::Spawn;
}

// назва як у списку Objects
inline std::string placeName(const PlaceRef& place) {
    switch (place.kind) {
        case PlaceKind::Robot: return "[Robot]";
        case PlaceKind::Spawn: return "[Spawn] Point";
        case PlaceKind::Waypoint: return "[Waypoint] #" + std::to_string(place.index + 1);
        default: return "-";
    }
}
