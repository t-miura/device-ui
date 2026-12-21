#include "graphics/map/QzssMapGeometry.h"
#include <doctest/doctest.h>

TEST_CASE("QZSS map uses only coordinates carried by recognized report fields")
{
    const auto locations = QzssMap::parseLocations("震源座標 35.500000,139.500000\n"
                                                   "台風中心 -12.000000,155.000000\n"
                                                   "主範囲中心 36.000000,140.000000\n"
                                                   "追加範囲中心 37.000000,141.000000\n"
                                                   "追加範囲中心 37.000000,141.000000\n"
                                                   "震源座標 91,0\n"
                                                   "主範囲中心 35,nan\n"
                                                   "その他 35,140");
    REQUIRE(locations.size() == 4);
    CHECK(locations[0].lat == doctest::Approx(35.5));
    CHECK(locations[1].lat == doctest::Approx(-12));
    CHECK(locations[3].lon == doctest::Approx(141));
}

TEST_CASE("QZSS map fits current location and target together at an appropriate zoom")
{
    const QzssMap::Location current{35.6895, 139.6917, "Here", true};
    const QzssMap::Location nearby{35.6900, 139.6920, "Main"};
    const QzssMap::Location distant{38.2682, 140.8694, "Main"};
    const auto nearView = QzssMap::fit({current, nearby}, 300, 150);
    const auto farView = QzssMap::fit({current, distant}, 300, 150);
    CHECK(nearView.zoom > farView.zoom);
    for (const auto &location : {current, distant}) {
        const auto point = farView.screenPosition(location);
        CHECK(point.x >= 30);
        CHECK(point.x <= 270);
        CHECK(point.y >= 22);
        CHECK(point.y <= 128);
    }
    CHECK(farView.metersPerPixel() > 0);
    CHECK(QzssMap::distanceMeters(current, distant) > 250000);
}

TEST_CASE("QZSS map fits points across the date line and at high latitudes")
{
    const auto dateLine = QzssMap::fit({{0, 179.8, "Here", true}, {0, -179.8, "Main"}}, 300, 150);
    CHECK(dateLine.zoom > 6);
    const std::vector<QzssMap::Location> poles = {{85, 0, "Here", true}, {-85, 0, "Main"}};
    const auto global = QzssMap::fit(poles, 300, 150);
    for (const auto &location : poles) {
        const auto point = global.screenPosition(location);
        CHECK(point.y >= 22);
        CHECK(point.y <= 128);
    }
}

TEST_CASE("DCX ellipses attach their dimensions to the corresponding center")
{
    auto locations = QzssMap::parseLocations("主範囲中心 35.000000,139.000000\n"
                                             "長半径 10.5km／短半径 2km／方位 45°（東基準）\n"
                                             "追加範囲中心 36.000000,140.000000\n\n"
                                             "長半径 5km／短半径 3km／方位 -30°（東基準）");
    REQUIRE(locations.size() == 2);
    REQUIRE(locations[0].ellipse.valid());
    REQUIRE(locations[1].ellipse.valid());
    CHECK(locations[0].ellipse.majorKm == doctest::Approx(10.5));
    CHECK(locations[0].ellipse.minorKm == doctest::Approx(2));
    CHECK(locations[0].ellipse.angleDegrees == doctest::Approx(45));
    CHECK(locations[1].ellipse.angleDegrees == doctest::Approx(-30));
    CHECK_FALSE(QzssMap::parseEllipse("長半径 1km／短半径 2km／方位 0°（東基準）").valid());
    CHECK_FALSE(QzssMap::parseEllipse("長半径 10km／短半径 2km／方位 nan°（東基準）").valid());
}

TEST_CASE("DCX ellipse coordinates honor east-referenced azimuth and fit their full extent")
{
    QzssMap::Location target{35, 139, "Main"};
    target.ellipse = {100, 20, 0};
    const auto east = QzssMap::ellipsePoint(target, 0);
    const auto north = QzssMap::ellipsePoint(target, QzssMap::ellipseSegments / 4);
    CHECK(east.lon > target.lon);
    CHECK(north.lat > target.lat);
    CHECK(QzssMap::distanceMeters(target, east) == doctest::Approx(100000).epsilon(0.00001));
    CHECK(QzssMap::distanceMeters(target, north) == doctest::Approx(20000).epsilon(0.00001));
    target.ellipse.angleDegrees = 45;
    const auto northeast = QzssMap::ellipsePoint(target, 0);
    CHECK(northeast.lat > target.lat);
    CHECK(northeast.lon > target.lon);
    target.ellipse.angleDegrees = -45;
    const auto southeast = QzssMap::ellipsePoint(target, 0);
    CHECK(southeast.lat < target.lat);
    CHECK(southeast.lon > target.lon);
    const QzssMap::Location here{35.01, 139.01, "Here", true};
    const auto fit = QzssMap::fit({target, here}, 300, 150);
    CHECK(fit.zoom < QzssMap::fit({{target.lat, target.lon, "Main"}, here}, 300, 150).zoom);
    for (size_t i = 0; i < QzssMap::ellipseSegments; ++i) {
        const auto point = fit.screenPosition(QzssMap::ellipsePoint(target, i));
        CHECK(point.x >= 30);
        CHECK(point.x <= 270);
        CHECK(point.y >= 22);
        CHECK(point.y <= 128);
    }
}
