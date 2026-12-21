#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace QzssMap
{
struct Ellipse {
    double majorKm = 0;
    double minorKm = 0;
    double angleDegrees = 0;

    bool valid() const
    {
        return std::isfinite(majorKm) && std::isfinite(minorKm) && std::isfinite(angleDegrees) && majorKm > 0 &&
               majorKm <= 2500 && minorKm > 0 && minorKm <= majorKm && std::abs(angleDegrees) <= 90;
    }
};

struct Location {
    double lat;
    double lon;
    const char *label;
    bool current = false;
    Ellipse ellipse{};
};

inline constexpr double pi = 3.14159265358979323846;
inline constexpr double earthRadius = 6378137.0;
inline constexpr double maxMercatorLatitude = 85.05112878;
inline constexpr size_t ellipseSegments = 96;

inline bool validCoordinates(double lat, double lon)
{
    return std::isfinite(lat) && std::isfinite(lon) && std::abs(lat) <= 90 && std::abs(lon) <= 180;
}

inline Ellipse parseEllipse(std::string_view line)
{
    const std::string text(line);
    const char *cursor = text.c_str();
    const auto read = [&](std::string_view prefix, std::string_view suffix, double &value) {
        if (!std::string_view(cursor).starts_with(prefix))
            return false;
        cursor += prefix.size();
        char *end = nullptr;
        value = std::strtod(cursor, &end);
        if (end == cursor || !std::string_view(end).starts_with(suffix))
            return false;
        cursor = end + suffix.size();
        return true;
    };
    Ellipse ellipse;
    if (read("長半径 ", "km／", ellipse.majorKm) && read("短半径 ", "km／", ellipse.minorKm) &&
        read("方位 ", "°（東基準）", ellipse.angleDegrees) && *cursor == '\0' && ellipse.valid())
        return ellipse;
    return {};
}

inline std::vector<Location> parseLocations(std::string_view text)
{
    struct Field {
        std::string_view prefix;
        const char *label;
    };
    constexpr Field fields[] = {
        {"震源座標 ", "Epicenter"}, {"台風中心 ", "Typhoon"}, {"主範囲中心 ", "Main"}, {"追加範囲中心 ", "Additional"}};
    std::vector<Location> locations;
    size_t pendingEllipse = static_cast<size_t>(-1);
    while (!text.empty()) {
        const auto end = text.find('\n');
        auto line = text.substr(0, end);
        if (line.ends_with('\r'))
            line.remove_suffix(1);
        if (line.starts_with("長半径 ") && pendingEllipse < locations.size()) {
            locations[pendingEllipse].ellipse = parseEllipse(line);
            pendingEllipse = static_cast<size_t>(-1);
        } else if (!line.empty()) {
            pendingEllipse = static_cast<size_t>(-1);
        }
        for (const auto &field : fields) {
            if (!line.starts_with(field.prefix))
                continue;
            const std::string pair(line.substr(field.prefix.size()));
            char *afterLat = nullptr;
            const double lat = std::strtod(pair.c_str(), &afterLat);
            if (afterLat == pair.c_str() || *afterLat != ',')
                break;
            char *afterLon = nullptr;
            const double lon = std::strtod(afterLat + 1, &afterLon);
            if (afterLon == afterLat + 1 || (*afterLon != '\0' && *afterLon != '\r') || !validCoordinates(lat, lon))
                break;
            auto existing = std::find_if(locations.begin(), locations.end(), [&](const Location &location) {
                return location.lat == lat && location.lon == lon && std::string_view(location.label) == field.label;
            });
            const size_t index = static_cast<size_t>(existing - locations.begin());
            if (existing == locations.end())
                locations.push_back({lat, lon, field.label});
            if (field.prefix == "主範囲中心 " || field.prefix == "追加範囲中心 ")
                pendingEllipse = index;
            break;
        }
        if (end == text.npos)
            break;
        text.remove_prefix(end + 1);
    }
    return locations;
}

inline Location ellipsePoint(const Location &location, size_t index)
{
    const double t = 2 * pi * (index % ellipseSegments) / ellipseSegments;
    // CAMF A16 is positive from east toward north.
    const double angle = location.ellipse.angleDegrees * pi / 180.0;
    const double major = location.ellipse.majorKm * 1000 * std::cos(t);
    const double minor = location.ellipse.minorKm * 1000 * std::sin(t);
    const double east = major * std::cos(angle) - minor * std::sin(angle);
    const double north = major * std::sin(angle) + minor * std::cos(angle);
    const double bearing = std::atan2(east, north);
    const double distance = std::hypot(east, north) / earthRadius;
    const double latitude = location.lat * pi / 180.0;
    const double lat = std::asin(std::clamp(
        std::sin(latitude) * std::cos(distance) + std::cos(latitude) * std::sin(distance) * std::cos(bearing), -1.0, 1.0));
    const double lon = location.lon * pi / 180.0 + std::atan2(std::sin(bearing) * std::sin(distance) * std::cos(latitude),
                                                              std::cos(distance) - std::sin(latitude) * std::sin(lat));
    return {lat * 180.0 / pi, std::remainder(lon * 180.0 / pi, 360.0), location.label};
}

struct Point {
    double x;
    double y;
};

inline Point worldPosition(const Location &location, double referenceX)
{
    const double x = (location.lon + 180.0) / 360.0;
    const double latitude = std::clamp(location.lat, -maxMercatorLatitude, maxMercatorLatitude) * pi / 180.0;
    return {referenceX + std::remainder(x - referenceX, 1.0),
            std::clamp((1.0 - std::asinh(std::tan(latitude)) / pi) / 2.0, 0.0, 1.0)};
}

struct Viewport {
    Point center{};
    double referenceX = 0;
    unsigned zoom = 0;
    double worldPixels = 256;
    int width = 0;
    int height = 0;

    Point screenPosition(const Location &location) const
    {
        const auto p = worldPosition(location, referenceX);
        return {(p.x - center.x) * worldPixels + width / 2.0, (p.y - center.y) * worldPixels + height / 2.0};
    }

    double metersPerPixel() const
    {
        const double latitude = std::atan(std::sinh(pi * (1 - 2 * center.y)));
        return 2 * pi * earthRadius * std::cos(latitude) / worldPixels;
    }
};

inline Viewport fit(const std::vector<Location> &locations, int width, int height, int tileSize = 256)
{
    Viewport result;
    result.width = width;
    result.height = height;
    result.worldPixels = tileSize;
    if (locations.empty())
        return result;
    result.referenceX = (locations.front().lon + 180.0) / 360.0;
    Point min = worldPosition(locations.front(), result.referenceX);
    Point max = min;
    const auto include = [&](const Location &location) {
        const auto p = worldPosition(location, result.referenceX);
        min.x = std::min(min.x, p.x);
        min.y = std::min(min.y, p.y);
        max.x = std::max(max.x, p.x);
        max.y = std::max(max.y, p.y);
    };
    for (const auto &location : locations) {
        include(location);
        if (location.ellipse.valid()) {
            for (size_t i = 0; i < ellipseSegments; ++i)
                include(ellipsePoint(location, i));
        }
    }
    result.center = {(min.x + max.x) / 2, (min.y + max.y) / 2};
    const double usableWidth = std::max(1, width - 64);
    const double usableHeight = std::max(1, height - 48);
    if (max.x > min.x)
        result.worldPixels = std::min(result.worldPixels, usableWidth / (max.x - min.x));
    if (max.y > min.y)
        result.worldPixels = std::min(result.worldPixels, usableHeight / (max.y - min.y));
    const auto maxZoom = (min.x == max.x && min.y == max.y) ? 14U : 18U;
    for (unsigned zoom = 1; zoom <= maxZoom; ++zoom) {
        const double world = std::ldexp(static_cast<double>(tileSize), zoom);
        if ((max.x - min.x) * world > usableWidth || (max.y - min.y) * world > usableHeight)
            break;
        result.zoom = zoom;
        result.worldPixels = world;
    }
    return result;
}

inline double distanceMeters(const Location &a, const Location &b)
{
    const double latA = a.lat * pi / 180.0;
    const double latB = b.lat * pi / 180.0;
    const double sinLat = std::sin((latB - latA) / 2);
    const double sinLon = std::sin(std::remainder(b.lon - a.lon, 360.0) * pi / 360.0);
    const double h = sinLat * sinLat + std::cos(latA) * std::cos(latB) * sinLon * sinLon;
    return 2 * earthRadius * std::asin(std::sqrt(std::clamp(h, 0.0, 1.0)));
}
} // namespace QzssMap
