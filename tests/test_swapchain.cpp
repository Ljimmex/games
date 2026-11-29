#include "ski_render/swapchain_config.hpp"

#include <catch2/catch_test_macros.hpp>

using ski::render::PlanOutcome;
using ski::render::PresentStatus;
using ski::render::SurfaceSupport;
using ski::render::SwapchainRequest;
using ski::render::classify_present_status;
using ski::render::plan_swapchain;

namespace {

constexpr uint32_t k_undefined_extent = 0xFFFFFFFFu;

SurfaceSupport support_with(VkExtent2D current, VkExtent2D min_extent, VkExtent2D max_extent) {
    SurfaceSupport support{};
    support.caps.minImageCount           = 2;
    support.caps.maxImageCount           = 0;  // 0 == no limit
    support.caps.currentExtent           = current;
    support.caps.minImageExtent          = min_extent;
    support.caps.maxImageExtent          = max_extent;
    support.caps.currentTransform        = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    support.caps.supportedCompositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    support.formats = {
        {VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR},
        {VK_FORMAT_B8G8R8A8_SRGB,  VK_COLOR_SPACE_SRGB_NONLINEAR_KHR},
    };
    support.present_modes = {VK_PRESENT_MODE_FIFO_KHR, VK_PRESENT_MODE_MAILBOX_KHR};
    return support;
}

SurfaceSupport default_support() {
    return support_with({1280, 720}, {1, 1}, {8192, 8192});
}

} // namespace

TEST_CASE("swapchain plan prefers an sRGB format", "[render][swapchain]") {
    const auto result = plan_swapchain(default_support(), {});
    REQUIRE(result.outcome == PlanOutcome::Ok);
    CHECK(result.plan.format.format == VK_FORMAT_B8G8R8A8_SRGB);
    CHECK(result.plan.format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR);
}

TEST_CASE("swapchain plan falls back to the first reported format", "[render][swapchain]") {
    auto support = default_support();
    support.formats = {
        {VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR},
    };

    const auto result = plan_swapchain(support, {});
    REQUIRE(result.outcome == PlanOutcome::Ok);
    CHECK(result.plan.format.format == VK_FORMAT_R8G8B8A8_UNORM);
}

TEST_CASE("swapchain plan rejects a surface without formats", "[render][swapchain]") {
    auto support = default_support();
    support.formats.clear();

    const auto result = plan_swapchain(support, {});
    CHECK(result.outcome == PlanOutcome::NoFormats);
    CHECK_FALSE(result.usable());
}

TEST_CASE("swapchain plan uses the driver-reported extent verbatim", "[render][swapchain]") {
    auto support = default_support();
    support.caps.currentExtent = {1600, 900};

    SwapchainRequest request;
    request.preferred_extent = {640, 480};  // must be ignored

    const auto result = plan_swapchain(support, request);
    REQUIRE(result.outcome == PlanOutcome::Ok);
    CHECK(result.plan.extent.width == 1600);
    CHECK(result.plan.extent.height == 900);
}

TEST_CASE("swapchain plan clamps the preferred extent when undefined", "[render][swapchain]") {
    auto support = support_with({k_undefined_extent, k_undefined_extent},
                                {320, 240}, {4096, 2160});

    SwapchainRequest request;
    request.preferred_extent = {5000, 100};

    const auto result = plan_swapchain(support, request);
    REQUIRE(result.outcome == PlanOutcome::Ok);
    CHECK(result.plan.extent.width == 4096);   // clamped to max
    CHECK(result.plan.extent.height == 240);   // clamped to min
}

TEST_CASE("swapchain plan treats a zero-sized surface as suspended", "[render][swapchain]") {
    auto support = support_with({0, 0}, {1, 1}, {8192, 8192});

    const auto result = plan_swapchain(support, {});
    CHECK(result.outcome == PlanOutcome::Suspended);
    CHECK_FALSE(result.usable());
}

TEST_CASE("swapchain plan clamps image count to driver limits", "[render][swapchain]") {
    SwapchainRequest request;
    request.preferred_image_count = 3;

    SECTION("no upper limit keeps the preference") {
        const auto result = plan_swapchain(default_support(), request);
        REQUIRE(result.outcome == PlanOutcome::Ok);
        CHECK(result.plan.image_count == 3);
    }

    SECTION("raised minimum wins") {
        auto support = default_support();
        support.caps.minImageCount = 4;
        const auto result = plan_swapchain(support, request);
        REQUIRE(result.outcome == PlanOutcome::Ok);
        CHECK(result.plan.image_count == 4);
    }

    SECTION("upper limit caps the preference") {
        auto support = default_support();
        support.caps.maxImageCount = 2;
        const auto result = plan_swapchain(support, request);
        REQUIRE(result.outcome == PlanOutcome::Ok);
        CHECK(result.plan.image_count == 2);
    }
}

TEST_CASE("swapchain plan picks FIFO when vsync is requested", "[render][swapchain]") {
    auto support = default_support();
    support.present_modes = {VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR,
                             VK_PRESENT_MODE_FIFO_KHR};

    SwapchainRequest request;
    request.prefer_vsync = true;

    const auto result = plan_swapchain(support, request);
    REQUIRE(result.outcome == PlanOutcome::Ok);
    CHECK(result.plan.present_mode == VK_PRESENT_MODE_FIFO_KHR);
}

TEST_CASE("swapchain plan prefers MAILBOX without vsync", "[render][swapchain]") {
    auto support = default_support();

    SwapchainRequest request;
    request.prefer_vsync = false;

    const auto result = plan_swapchain(support, request);
    REQUIRE(result.outcome == PlanOutcome::Ok);
    CHECK(result.plan.present_mode == VK_PRESENT_MODE_MAILBOX_KHR);
}

TEST_CASE("swapchain plan falls back to IMMEDIATE then FIFO", "[render][swapchain]") {
    SwapchainRequest request;
    request.prefer_vsync = false;

    SECTION("IMMEDIATE available") {
        auto support = default_support();
        support.present_modes = {VK_PRESENT_MODE_FIFO_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR};
        const auto result = plan_swapchain(support, request);
        REQUIRE(result.outcome == PlanOutcome::Ok);
        CHECK(result.plan.present_mode == VK_PRESENT_MODE_IMMEDIATE_KHR);
    }

    SECTION("only FIFO available") {
        auto support = default_support();
        support.present_modes = {VK_PRESENT_MODE_FIFO_KHR};
        const auto result = plan_swapchain(support, request);
        REQUIRE(result.outcome == PlanOutcome::Ok);
        CHECK(result.plan.present_mode == VK_PRESENT_MODE_FIFO_KHR);
    }

    SECTION("empty mode list still yields FIFO") {
        auto support = default_support();
        support.present_modes.clear();
        const auto result = plan_swapchain(support, request);
        REQUIRE(result.outcome == PlanOutcome::Ok);
        CHECK(result.plan.present_mode == VK_PRESENT_MODE_FIFO_KHR);
    }
}

TEST_CASE("swapchain plan keeps the driver transform and single layer", "[render][swapchain]") {
    auto support = default_support();
    support.caps.currentTransform = VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR;

    const auto result = plan_swapchain(support, {});
    REQUIRE(result.outcome == PlanOutcome::Ok);
    CHECK(result.plan.transform == VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR);
    CHECK(result.plan.array_layers == 1);
    CHECK(result.plan.clipped);
}

TEST_CASE("swapchain plan prefers OPAQUE composite alpha", "[render][swapchain]") {
    auto support = default_support();
    support.caps.supportedCompositeAlpha =
        VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR | VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;

    const auto result = plan_swapchain(support, {});
    REQUIRE(result.outcome == PlanOutcome::Ok);
    CHECK(result.plan.composite_alpha == VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR);
}

TEST_CASE("swapchain plan uses the only supported composite alpha", "[render][swapchain]") {
    auto support = default_support();
    support.caps.supportedCompositeAlpha = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;

    const auto result = plan_swapchain(support, {});
    REQUIRE(result.outcome == PlanOutcome::Ok);
    CHECK(result.plan.composite_alpha == VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR);
}

TEST_CASE("present results are classified for swapchain rebuilds", "[render][swapchain]") {
    CHECK(classify_present_status(VK_SUCCESS) == PresentStatus::Ok);
    CHECK(classify_present_status(VK_SUBOPTIMAL_KHR) == PresentStatus::Suboptimal);
    CHECK(classify_present_status(VK_ERROR_OUT_OF_DATE_KHR) == PresentStatus::OutOfDate);
    CHECK(classify_present_status(VK_ERROR_SURFACE_LOST_KHR) == PresentStatus::Fatal);
    CHECK(classify_present_status(VK_ERROR_DEVICE_LOST) == PresentStatus::Fatal);
}
