#include <catch2/catch_test_macros.hpp>
#include "Utils/CompositePool.h"

#include <array>
#include <vector>

TEST_CASE("Empty pool has no free slot", "[composite_pool]") {
	gamescope::CompositePool pool;
	REQUIRE_FALSE(pool.SelectFree(0, [](size_t) { return false; }).has_value());
}

TEST_CASE("Round-robin skips slots still held by the compositor", "[composite_pool]") {
	gamescope::CompositePool pool;
	// Slot 0 is still scanning out on the CRTC, slot 2 is current on the surface,
	// and slot 1 was released out of order when slot 2 superseded it.
	std::array<bool, 3> busy{ true, false, true };

	auto picked = pool.SelectFree(busy.size(), [&](size_t i) { return busy[i]; });
	REQUIRE(picked.has_value());
	REQUIRE(*picked == 1);
}

TEST_CASE("Round-robin advances across freed slots so slots rest before reuse", "[composite_pool]") {
	gamescope::CompositePool pool;
	std::array<bool, 4> busy{ false, false, false, false };

	REQUIRE(pool.SelectFree(busy.size(), [&](size_t i) { return busy[i]; }) == 0);
	REQUIRE(pool.SelectFree(busy.size(), [&](size_t i) { return busy[i]; }) == 1);
	REQUIRE(pool.SelectFree(busy.size(), [&](size_t i) { return busy[i]; }) == 2);
	REQUIRE(pool.SelectFree(busy.size(), [&](size_t i) { return busy[i]; }) == 3);
	REQUIRE(pool.SelectFree(busy.size(), [&](size_t i) { return busy[i]; }) == 0);
}

TEST_CASE("All busy slots return empty until one is released", "[composite_pool]") {
	gamescope::CompositePool pool;
	std::array<bool, 4> busy{ true, true, true, true };

	REQUIRE_FALSE(pool.SelectFree(busy.size(), [&](size_t i) { return busy[i]; }).has_value());

	busy[2] = false;
	REQUIRE(pool.SelectFree(busy.size(), [&](size_t i) { return busy[i]; }) == 2);

	busy[2] = true;
	REQUIRE_FALSE(pool.SelectFree(busy.size(), [&](size_t i) { return busy[i]; }).has_value());
}

TEST_CASE("Pool growth and reset handle scanout-to-composite handoff without overwriting busy buffers", "[composite_pool]") {
	gamescope::CompositePool pool;
	constexpr size_t kMaxSlots = 4;
	std::vector<bool> busy;

	auto acquire = [&]() -> std::optional<size_t> {
		if (auto idx = pool.SelectFree(busy.size(), [&](size_t i) { return busy[i]; }))
			return idx;
		if (busy.size() < kMaxSlots) {
			busy.push_back(false);
			return busy.size() - 1;
		}
		return std::nullopt;
	};

	// Fill 3 slots simultaneously (scanout, pending flip, current surface).
	auto s0 = acquire();
	REQUIRE(s0 == 0);
	busy[*s0] = true;

	auto s1 = acquire();
	REQUIRE(s1 == 1);
	busy[*s1] = true;

	auto s2 = acquire();
	REQUIRE(s2 == 2);
	busy[*s2] = true;

	// Handoff keeps all 3 held: pool grows to 4th slot instead of overwriting slot 0.
	auto s3 = acquire();
	REQUIRE(s3 == 3);
	REQUIRE_FALSE(busy[*s3]);
	busy[*s3] = true;

	// Replacing surface releases slot 2 out of order while slot 0 is still scanning out.
	busy[2] = false;
	auto s4 = acquire();
	REQUIRE(s4 == 2);
	REQUIRE_FALSE(busy[*s4]);
	busy[*s4] = true;

	// All 4 busy now -> must refuse reuse until release.
	REQUIRE_FALSE(acquire().has_value());

	// Resize resets the pool.
	busy.clear();
	pool.Reset();
	REQUIRE(acquire() == 0);
}
