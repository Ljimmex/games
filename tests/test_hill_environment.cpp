#include "ski_scene/hill_environment.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <numeric>

namespace {

ski::scene::EnvironmentZone broad_zone() {
    ski::scene::EnvironmentZone zone;
    zone.id = "mask-test";
    zone.polygon = {{-100, -100}, {200, -100}, {200, 100}, {-100, 100}};
    return zone;
}

bool same_tree(const ski::scene::EnvironmentTree& a, const ski::scene::EnvironmentTree& b) {
    return a.zoneId == b.zoneId && a.index == b.index && a.base == b.base &&
           a.height == b.height && a.material == b.material;
}

} // namespace

TEST_CASE("Environment zones are reproducible and have independent random streams", "[hill-10]") {
    const auto definition = ski::sim::hill::load_hill(SKI_TEST_HILL);
    const ski::sim::hill::HillProfile profile(definition);
    const auto layout = ski::scene::make_environment_layout(profile);
    const auto trees = ski::scene::scatter_environment_trees(profile, layout, 2027);
    const auto repeat = ski::scene::scatter_environment_trees(profile, layout, 2027);
    const auto other = ski::scene::scatter_environment_trees(profile, layout, 17);
    REQUIRE(trees.size() == 38);
    REQUIRE(ski::scene::environment_tree_hash(trees) == ski::scene::environment_tree_hash(repeat));
    REQUIRE(ski::scene::environment_tree_hash(trees) != ski::scene::environment_tree_hash(other));
    REQUIRE(std::equal(trees.begin(), trees.end(), repeat.begin(), same_tree));
    for (const auto& tree : trees) {
        const auto zone = std::ranges::find_if(layout.zones, [&tree](const auto& candidate) {
            return candidate.id == tree.zoneId;
        });
        REQUIRE(zone != layout.zones.end());
        REQUIRE(ski::scene::evaluate_environment_candidate(profile, *zone, layout.exclusions,
            tree.base.x, tree.base.z, tree.height * .30) == ski::scene::EnvironmentPlacementStatus::Ok);
    }

    auto extended = layout;
    auto extra = layout.zones.front();
    extra.id = "added-zone";
    extra.treeCount = 3;
    extended.zones.insert(extended.zones.begin(), extra);
    const auto with_extra = ski::scene::scatter_environment_trees(profile, extended, 2027);
    REQUIRE(with_extra.size() == trees.size() + 3);
    for (const auto& original : trees) {
        const auto match = std::ranges::find_if(with_extra, [&original](const auto& candidate) {
            return candidate.zoneId == original.zoneId && candidate.index == original.index;
        });
        REQUIRE(match != with_extra.end());
        REQUIRE(same_tree(original, *match));
    }
}

TEST_CASE("Environment masks reject course track camera and infrastructure", "[hill-10]") {
    const auto definition = ski::sim::hill::load_hill(SKI_TEST_HILL);
    const ski::sim::hill::HillProfile profile(definition);
    const auto layout = ski::scene::make_environment_layout(profile);
    const auto zone = broad_zone();
    using ski::scene::EnvironmentPlacementStatus;
    REQUIRE(ski::scene::evaluate_environment_candidate(profile, zone, layout.exclusions,
        10, 0, .1) == EnvironmentPlacementStatus::Course);
    REQUIRE(ski::scene::evaluate_environment_candidate(profile, zone, layout.exclusions,
        -10, 0, .1) == EnvironmentPlacementStatus::Track);

    const auto at = profile.landing().sample(10);
    REQUIRE(ski::scene::evaluate_environment_candidate(profile, zone, layout.exclusions,
        10, at.width * .5 + 4, .1) == EnvironmentPlacementStatus::Camera);
    const auto stand = profile.outrun().sample(std::midpoint(profile.outrun().min_x(),
                                                              profile.outrun().max_x()));
    REQUIRE(ski::scene::evaluate_environment_candidate(profile, zone, layout.exclusions,
        stand.x, -stand.width * .5 - 5, .1) == EnvironmentPlacementStatus::Infrastructure);
}

TEST_CASE("Whole prefab outlines are checked at zone and exclusion edges", "[hill-10]") {
    const auto definition = ski::sim::hill::load_hill(SKI_TEST_HILL);
    const ski::sim::hill::HillProfile profile(definition);
    const auto layout = ski::scene::make_environment_layout(profile);
    auto zone = broad_zone();
    using ski::scene::EnvironmentPlacementStatus;

    zone.polygon = {{0, -50}, {20, -50}, {20, 50}, {0, 50}};
    REQUIRE(ski::scene::evaluate_environment_candidate(profile, zone, layout.exclusions,
        .1, -20, 1) == EnvironmentPlacementStatus::OutsideZone);
    REQUIRE(ski::scene::evaluate_environment_candidate(profile, zone, layout.exclusions,
        10, -20, 1) == EnvironmentPlacementStatus::Ok);
    zone = broad_zone();

    const auto at = profile.landing().sample(10);
    const double course_edge = -at.width * .5 - 2.1;
    REQUIRE(ski::scene::evaluate_environment_candidate(profile, zone, layout.exclusions,
        10, course_edge, .5) == EnvironmentPlacementStatus::Course);
    REQUIRE(ski::scene::evaluate_environment_candidate(profile, zone, layout.exclusions,
        10, course_edge, .05) == EnvironmentPlacementStatus::Ok);

    const double camera_edge = at.width * .5 + 8.1;
    REQUIRE(ski::scene::evaluate_environment_candidate(profile, zone, layout.exclusions,
        10, camera_edge, .5) == EnvironmentPlacementStatus::Camera);
    REQUIRE(ski::scene::evaluate_environment_candidate(profile, zone, layout.exclusions,
        10, camera_edge, .05) == EnvironmentPlacementStatus::Ok);
}
