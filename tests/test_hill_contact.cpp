#include "ski_sim/hill/hill_profile.hpp"
#include "ski_sim/physics/ski_rig.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>

using namespace ski::sim::hill;
using Catch::Matchers::WithinAbs;

TEST_CASE("Landing forecast sweeps both tilted skis and respects the hill limits", "[anim-06]") {
    using namespace ski::sim::physics;
    auto def = load_hill(SKI_TEST_HILL);
    def.landing = {{0,-2,8,0}, {68,-2,8,0}};
    def.outrun = {{68,-2,8,0}, {95,-2,8,0}};
    const HillProfile hill(def);
    const glm::dvec3 from{45,-1,0}, velocity{70,-2,0}, zero{0};
    const auto flat = predict_landing(hill, from, velocity, zero, {});
    REQUIRE(flat);
    REQUIRE_THAT(flat->seconds, WithinAbs(.5, 1e-10));
    REQUIRE(flat->normal == glm::dvec3(0,1,0));
    for (double side : ski_sides) {
        JumperPose pose;
        pose.skis[ski_index(side)].pitch.angle = -.15;
        const auto tip = predict_landing(hill, from, velocity, zero, pose);
        REQUIRE(tip);
        REQUIRE(tip->ski == ski_index(side));
        REQUIRE(tip->contactPosition.x > hill.outrun().min_x());
        REQUIRE_THAT(tip->seconds, WithinAbs((1. - 1.425 * std::sin(.15)) / 2., 1e-9));
        REQUIRE_THAT(tip->normalSpeedMps, WithinAbs(2., 1e-10));
        const auto falling = predict_landing(hill, from, velocity, {0,-9.81,0}, pose);
        REQUIRE(falling);
        REQUIRE(falling->seconds < tip->seconds);
        REQUIRE(falling->normalSpeedMps > tip->normalSpeedMps);
    }
    REQUIRE_FALSE(predict_landing(hill, {45,-1,6}, velocity, zero, {}));
    REQUIRE_FALSE(predict_landing(hill, {45,2,0}, velocity, zero, {}));
}

TEST_CASE("The individually pitched ski makes first contact", "[anim-05]") {
    using namespace ski::sim::physics;
    auto def=load_hill(SKI_TEST_HILL);
    def.landing={{0,-2,8,0}, {68,-2,8,0}};
    def.outrun={{68,-2,8,0}, {95,-2,8,0}};
    const HillProfile hill(def);
    for (double side : ski_sides) {
        JumperPose pose;
        pose.skis[ski_index(side)].pitch.angle=-.15;
        const auto hit=sweep_skis(hill,{25,-1.7,0},{25,-2.1,0},pose,pose);
        REQUIRE(hit);
        REQUIRE(hit->ski==ski_index(side));
        REQUIRE(hit->hit.position.z*side>0.);
        REQUIRE_THAT(hit->hit.position.x, WithinAbs(25.+1.425*std::cos(.15),1e-10));
        REQUIRE_THAT(ski_support(hill,{25,-2,0},pose), WithinAbs(1.425*std::sin(.15),1e-10));
    }
}

TEST_CASE("Either ski midpoint detects a convex crest missed by both ends", "[anim-03]") {
    using namespace ski::sim::physics;
    auto def = load_hill(SKI_TEST_HILL);
    def.landing = {{0,-2,8,4}, {4,-2,8,-4}}; // y = 2 - (x - 2)^2
    def.outrun = {{4,-2,8,-4}, {8,-10,8,0}};
    def.measuredMarkers.clear();
    const HillProfile hill(def);
    // The maximum lies strictly between stations, even for an oblique segment.
    REQUIRE_THAT(hill.landing().support_lift({.5, 1., 0}, {3., 1., .2}), WithinAbs(1., 1e-10));
    for (double side : {-1., 1.}) {
        const JumperPose pose{.bank = side * .2};
        const glm::dvec3 from{1.8, 2.3, 0}, to{1.8, 1.7, 0};
        const auto contact = sweep_skis(hill, from, to, pose, pose);
        REQUIRE(contact);
        REQUIRE_THAT(contact->hit.position.x, WithinAbs(2., 1e-10));
        REQUIRE(contact->hit.position.z * side > 0);
        REQUIRE(contact->hit.fraction > 0.);
        REQUIRE(contact->hit.fraction < .5);
        for (double station : {ski_stations.front(), ski_stations.back()}) {
            const auto offset = SkiRig(pose).offset(side, station);
            REQUIRE_FALSE(hill.sweep_contact(from + offset, to + offset));
        }
    }
}

TEST_CASE("Fast rotating skis keep the swept binding reference for distance", "[anim-03]") {
    using namespace ski::sim::physics;
    auto def = load_hill(SKI_TEST_HILL);
    def.landing = {{0,-2,8,0}, {68,-2,8,0}};
    def.outrun = {{68,-2,8,0}, {95,-2,8,0}};
    const HillProfile hill(def);
    const glm::dvec3 from{54.8,-1.7,0}, to = from + fixed_dt * glm::dvec3(48,-64,0);
    for (double sign : {-1., 1.}) {
        JumperPose a{.skiPitch = sign * .12, .bank = .1, .footStagger = .17};
        JumperPose b{.skiPitch = sign * .13, .bank = .11, .footStagger = .18};
        for (double side : ski_sides) {
            a.skis[ski_index(side)].yaw.angle = -side * .15;
            b.skis[ski_index(side)].yaw.angle = -side * .14;
        }
        const auto contact = sweep_skis(hill, from, to, a, b);
        REQUIRE(contact);
        REQUIRE(contact->offset.x * sign < -.8);
        const double t = contact->hit.fraction;
        REQUIRE(t > 0);
        REQUIRE(t < 1);
        const auto center = contact->hit.position - contact->offset;
        REQUIRE_THAT(glm::length(center - (from + t * (to - from))), WithinAbs(0., 1e-10));
        REQUIRE(hill.distance_at_contact(center.x) != hill.distance_at_contact(contact->hit.position.x));
    }
}

TEST_CASE("Contacts report authored K and HS distances", "[hill-contact]") {
    for (const auto path : {SKI_TEST_HILL, SKI_TRAINING_HILL}) {
        const auto def = load_hill(path);
        const HillProfile hill(def);
        for (const auto& marker : def.measuredMarkers) {
            const double h = hill.sample_height(marker.x);
            const auto hit = hill.sweep_contact({marker.x, h + 2, 0}, {marker.x, h - 6, 0});
            REQUIRE(hit);
            REQUIRE_THAT(hit->fraction, WithinAbs(0.25, 1e-12));
            REQUIRE(hit->position.y == h);
            REQUIRE(hill.distance_at_contact(hit->position.x) == marker.distanceMeters);
        }
        const auto& k = def.measuredMarkers.front();
        const auto& hs = def.measuredMarkers.back();
        REQUIRE(hill.distance_at_contact(k.x) == def.k);
        REQUIRE(hill.distance_at_contact(hs.x) == def.hs);
        REQUIRE_THAT(hill.distance_at_contact((k.x + hs.x) / 2), WithinAbs((def.k + def.hs) / 2, 1e-12));
        REQUIRE(hill.distance_at_contact(0) == 0);
        REQUIRE(hill.distance_at_contact(hill.outrun().max_x()) > def.hs);
    }
}

TEST_CASE("Landing queries respect the takeoff drop, width and outrun seam", "[hill-contact]") {
    const auto def = load_hill(SKI_TEST_HILL);
    const HillProfile hill(def);
    REQUIRE(hill.sample_height(0) == def.landing.front().y);
    REQUIRE_FALSE(hill.sweep_contact({-5, 5, 0}, {-1, -100, 0}));
    const double seam = hill.outrun().min_x();
    for (const double x : {0., 12., seam, seam + 4}) {
        const auto p = (x <= seam ? hill.landing() : hill.outrun()).sample(x);
        const auto n = hill.sample_normal(x);
        REQUIRE(n.y > 0);
        REQUIRE_THAT(n.x + n.y * p.slope, WithinAbs(0, 1e-12));
        REQUIRE_THAT(std::hypot(n.x, n.y), WithinAbs(1, 1e-12));
        REQUIRE(hill.sweep_contact({x, p.y + 1, p.width / 2}, {x, p.y - 1, p.width / 2}));
        REQUIRE_FALSE(hill.sweep_contact({x, p.y + 1, p.width / 2 + 1}, {x, p.y - 1, p.width / 2 + 1}));
        auto side = hill.sweep_contact({x, p.y - 1, p.width}, {x, p.y - 1, 0});
        REQUIRE(side);
        REQUIRE_THAT(side->fraction, WithinAbs(.5, 1e-12));
        auto resting = hill.sweep_contact({x, p.y, 0}, {x, p.y, 0});
        REQUIRE(resting);
        REQUIRE(resting->fraction == 0);
    }
    REQUIRE_THROWS_AS(hill.sample_height(-1), std::out_of_range);
    REQUIRE_THROWS_AS(hill.distance_at_contact(seam + 1000), std::out_of_range);
    REQUIRE_THROWS_AS(hill.sweep_contact({0, 0, 0}, {0, std::numeric_limits<double>::quiet_NaN(), 0}),
                      std::invalid_argument);
}

TEST_CASE("Sweeps find interior crossings and tangencies with both ends in air", "[hill-contact]") {
    auto def = load_hill(SKI_TEST_HILL);
    // y = -2 + 4*x - x*x, with a maximum of 2 at x = 2.
    def.landing = {{0, -2, 8, 4}, {4, -2, 8, -4}};
    def.outrun = {{4, -2, 8, -4}, {8, -10, 8, 0}};
    def.measuredMarkers.clear();
    const HillProfile hill(def);
    for (double start : {0., 4.}) {
        const double end = 4 - start;
        auto crossed = hill.sweep_contact({start, 1, 0}, {end, 1, 0});
        REQUIRE(crossed);
        REQUIRE_THAT(crossed->fraction, WithinAbs(.25, 1e-12));
        auto touch = hill.sweep_contact({start, 2, 0}, {end, 2, 0});
        REQUIRE(touch);
        REQUIRE_THAT(touch->fraction, WithinAbs(.5, 1e-12));
        REQUIRE_FALSE(hill.sweep_contact({start, 2.01, 0}, {end, 2.01, 0}));
    }
    REQUIRE_THROWS_AS(hill.distance_at_contact(2), std::domain_error);
}

TEST_CASE("A long sweep selects the first of three roots in a cubic span", "[hill-contact]") {
    auto def = load_hill(SKI_TEST_HILL);
    // y = (x-1)(x-2)(x-3). The earliest contact is at x=1.
    def.landing = {{0, -6, 4, 11}, {4, 6, 12, 11}};
    def.outrun = {{4, 6, 12, 11}, {8, 10, 12, 0}};
    def.measuredMarkers.clear();
    const HillProfile hill(def);
    const auto hit = hill.sweep_contact({-2, 0, 0}, {8, 0, 0});
    REQUIRE(hit);
    REQUIRE_THAT(hit->position.x, WithinAbs(1, 1e-12));
    REQUIRE_THAT(hit->fraction, WithinAbs(.3, 1e-12));
    // At z=4.5 the widening strip only admits the later root x=3.
    const auto later = hill.sweep_contact({-2, 0, 4.5}, {8, 0, 4.5});
    REQUIRE(later);
    REQUIRE_THAT(later->position.x, WithinAbs(3, 1e-12));
}

TEST_CASE("A tolerated authoring gap is closed for collision and mesh sampling", "[hill-contact]") {
    auto def = load_hill(SKI_TEST_HILL);
    const double seam = def.landing.back().x;
    def.outrun.front().x += 5e-7;
    const HillProfile hill(def);
    REQUIRE(hill.outrun().min_x() == seam);
    const double x = seam + 2e-7;
    const double h = hill.sample_height(x);
    const auto hit = hill.sweep_contact({x, h + 1, 0}, {x, h - 1, 0});
    REQUIRE(hit);
    REQUIRE_THAT(hit->position.y, WithinAbs(h, 1e-12));
}

TEST_CASE("Inverse distance mapping reproduces calibration anchors and interpolation", "[hill-07]") {
    for (const auto path : {SKI_TEST_HILL, SKI_TRAINING_HILL, SKI_ZAKOPANE_HILL}) {
        const auto def = load_hill(path);
        const HillProfile hill(def);
        REQUIRE(hill.has_distance_calibration());
        for (const auto& marker : def.measuredMarkers) {
            const auto target = hill.cross_section_at_distance(marker.distanceMeters);
            REQUIRE(target.status == DistanceQueryStatus::Ok);
            REQUIRE(target.x == marker.x);
            REQUIRE(target.y == hill.sample_height(marker.x));
            REQUIRE(target.normal == hill.sample_normal(marker.x));
            const auto expected = marker.x <= hill.landing().max_x()
                ? hill.landing().sample(marker.x) : hill.outrun().sample(marker.x);
            REQUIRE(target.width == expected.width);
        }
        for (std::size_t i = 1; i < def.measuredMarkers.size(); ++i) {
            const auto& a = def.measuredMarkers[i - 1];
            const auto& b = def.measuredMarkers[i];
            const double distance = std::midpoint(a.distanceMeters, b.distanceMeters);
            const auto target = hill.cross_section_at_distance(distance);
            REQUIRE(target.status == DistanceQueryStatus::Ok);
            REQUIRE_THAT(target.x, WithinAbs(std::midpoint(a.x, b.x), 1e-12));
            REQUIRE_THAT(hill.distance_at_contact(target.x), WithinAbs(distance, 1e-12));
        }
    }
}

TEST_CASE("Inverse distance mapping reports physical boundaries and outrun targets", "[hill-07]") {
    const auto def = load_hill(SKI_TEST_HILL);
    const HillProfile hill(def);
    const double start = hill.landing().min_x();
    const double end = hill.outrun().max_x();
    const double low = hill.distance_at_contact(start);
    const double high = hill.distance_at_contact(end);

    const auto first = hill.cross_section_at_distance(low);
    const auto last = hill.cross_section_at_distance(high);
    REQUIRE(first.status == DistanceQueryStatus::Ok);
    REQUIRE(last.status == DistanceQueryStatus::Ok);
    REQUIRE(first.x == start);
    REQUIRE(last.x == end);
    REQUIRE(hill.cross_section_at_distance(low - .01).status == DistanceQueryStatus::BeforeLanding);
    REQUIRE(hill.cross_section_at_distance(high + .01).status == DistanceQueryStatus::AfterOutrun);

    const double outrun_x = hill.outrun().min_x() + 4;
    const auto outrun = hill.cross_section_at_distance(hill.distance_at_contact(outrun_x));
    REQUIRE(outrun.status == DistanceQueryStatus::Ok);
    REQUIRE_THAT(outrun.x, WithinAbs(outrun_x, 1e-12));
    REQUIRE(outrun.x > hill.landing().max_x());
    REQUIRE(outrun.width == hill.outrun().sample(outrun_x).width);
    REQUIRE_THROWS_AS(hill.cross_section_at_distance(std::numeric_limits<double>::quiet_NaN()),
                      std::invalid_argument);
    REQUIRE_THROWS_AS(hill.cross_section_at_distance(std::numeric_limits<double>::infinity()),
                      std::invalid_argument);
}

TEST_CASE("Inverse distance mapping exposes missing or insufficient calibration", "[hill-07]") {
    auto def = load_hill(SKI_TEST_HILL);
    def.measuredMarkers.clear();
    const HillProfile uncalibrated(def);
    REQUIRE_FALSE(uncalibrated.has_distance_calibration());
    REQUIRE(uncalibrated.cross_section_at_distance(def.k).status == DistanceQueryStatus::Uncalibrated);

    def.measuredMarkers = {{0, 60}};
    const HillProfile single_marker(def);
    REQUIRE_FALSE(single_marker.has_distance_calibration());
    REQUIRE(single_marker.cross_section_at_distance(def.k).status == DistanceQueryStatus::Uncalibrated);
}
