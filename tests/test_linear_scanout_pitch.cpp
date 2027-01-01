#include <catch2/catch_test_macros.hpp>

#include "linear_scanout_pitch.h"

TEST_CASE("AlignLinearScanoutPitch rounds unaligned linear strides up to 64 bytes", "[linear_scanout_pitch]") {
	// 1366x768 AR24 (4 bpp): 1366 * 4 = 5464 (5464 % 64 == 24) -> 5504
	REQUIRE( AlignLinearScanoutPitch( 5464 ) == 5504 );
	REQUIRE( ( AlignLinearScanoutPitch( 5464 ) % 64 ) == 0 );

	// 16-byte aligned pitch (5472 % 64 == 32) -> 5504
	REQUIRE( AlignLinearScanoutPitch( 5472 ) == 5504 );

	// Small non-aligned widths such as 24px cursor (96B) and 1px (4B)
	REQUIRE( AlignLinearScanoutPitch( 96 ) == 128 );
	REQUIRE( AlignLinearScanoutPitch( 4 ) == 64 );

	// Already 64-byte aligned strides remain unchanged
	REQUIRE( AlignLinearScanoutPitch( 64 ) == 64 );
	REQUIRE( AlignLinearScanoutPitch( 5440 ) == 5440 ); // 1360 * 4
	REQUIRE( AlignLinearScanoutPitch( 5504 ) == 5504 );
	REQUIRE( AlignLinearScanoutPitch( 7680 ) == 7680 ); // 1920 * 4
	REQUIRE( AlignLinearScanoutPitch( 5120 ) == 5120 ); // 1280 * 4

	// Edge cases: zero, overflow, and non-power-of-two alignment
	REQUIRE( AlignLinearScanoutPitch( 0 ) == 0 );
	REQUIRE( AlignLinearScanoutPitch( UINT64_MAX ) == UINT64_MAX );
	REQUIRE( AlignLinearScanoutPitch( 5464, 48 ) == 5464 );
}

TEST_CASE("NeedsLinearScanoutPitchAlignment only triggers for unaligned single-plane linear images", "[linear_scanout_pitch]") {
	uint64_t aligned = 0;

	SECTION("1366x768 linear AR24 from Intel ANV/hasvk needs alignment") {
		REQUIRE( NeedsLinearScanoutPitchAlignment( DRM_FORMAT_MOD_LINEAR, 1, 5464, &aligned ) );
		REQUIRE( aligned == 5504 );
	}

	SECTION("already 64-byte aligned linear image does not need recreation") {
		aligned = 0;
		REQUIRE_FALSE( NeedsLinearScanoutPitchAlignment( DRM_FORMAT_MOD_LINEAR, 1, 5504, &aligned ) );
		REQUIRE( aligned == 0 );
		REQUIRE_FALSE( NeedsLinearScanoutPitchAlignment( DRM_FORMAT_MOD_LINEAR, 1, 5632, &aligned ) );
	}

	SECTION("tiled and invalid modifiers are left untouched") {
		REQUIRE_FALSE( NeedsLinearScanoutPitchAlignment( I915_FORMAT_MOD_X_TILED, 1, 5464, &aligned ) );
		REQUIRE_FALSE( NeedsLinearScanoutPitchAlignment( I915_FORMAT_MOD_Y_TILED, 1, 5464, &aligned ) );
		REQUIRE_FALSE( NeedsLinearScanoutPitchAlignment( DRM_FORMAT_MOD_INVALID, 1, 5464, &aligned ) );
	}

	SECTION("multi-plane and zero-pitch layouts are skipped") {
		REQUIRE_FALSE( NeedsLinearScanoutPitchAlignment( DRM_FORMAT_MOD_LINEAR, 2, 5464, &aligned ) );
		REQUIRE_FALSE( NeedsLinearScanoutPitchAlignment( DRM_FORMAT_MOD_LINEAR, 0, 5464, &aligned ) );
		REQUIRE_FALSE( NeedsLinearScanoutPitchAlignment( DRM_FORMAT_MOD_LINEAR, 1, 0, &aligned ) );
	}
}

TEST_CASE("BuildExplicitLinearModifierLayout zeroes Vulkan-required fields", "[linear_scanout_pitch]") {
	const VkSubresourceLayout layout = BuildExplicitLinearModifierLayout( 0, 5504 );
	REQUIRE( layout.offset == 0 );
	REQUIRE( layout.size == 0 );
	REQUIRE( layout.rowPitch == 5504 );
	REQUIRE( layout.arrayPitch == 0 );
	REQUIRE( layout.depthPitch == 0 );
}

TEST_CASE("SwapModifierListForExplicit replaces modifier list in pNext chain", "[linear_scanout_pitch]") {
	VkImageFormatListCreateInfo formatList = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO,
		.pNext = nullptr,
	};
	VkImageDrmFormatModifierListCreateInfoEXT modifierList = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_LIST_CREATE_INFO_EXT,
		.pNext = &formatList,
	};
	VkExternalMemoryImageCreateInfo externalInfo = {
		.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO,
		.pNext = &modifierList,
	};
	VkImageCreateInfo imageInfo = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
		.pNext = &externalInfo,
	};
	VkImageDrmFormatModifierExplicitCreateInfoEXT explicitInfo = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_EXPLICIT_CREATE_INFO_EXT,
		.pNext = nullptr,
	};

	SECTION("splices out modifier list while preserving surrounding pNext structs") {
		REQUIRE( SwapModifierListForExplicit( imageInfo, modifierList, explicitInfo ) );
		REQUIRE( imageInfo.pNext == &externalInfo );
		REQUIRE( externalInfo.pNext == &explicitInfo );
		REQUIRE( explicitInfo.pNext == &formatList );
		REQUIRE( formatList.pNext == nullptr );
	}

	SECTION("works when modifier list is first in pNext") {
		imageInfo.pNext = &modifierList;
		modifierList.pNext = nullptr;

		REQUIRE( SwapModifierListForExplicit( imageInfo, modifierList, explicitInfo ) );
		REQUIRE( imageInfo.pNext == &explicitInfo );
		REQUIRE( explicitInfo.pNext == nullptr );
	}

	SECTION("returns false if modifier list is not in chain") {
		imageInfo.pNext = &formatList;
		formatList.pNext = nullptr;

		REQUIRE_FALSE( SwapModifierListForExplicit( imageInfo, modifierList, explicitInfo ) );
		REQUIRE( imageInfo.pNext == &formatList );
	}
}
