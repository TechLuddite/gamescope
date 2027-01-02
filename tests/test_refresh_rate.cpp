#include <catch2/catch_test_macros.hpp>

#include <limits>

#include "refresh_rate.h"

using namespace gamescope;

TEST_CASE("TryConvertRefreshRateHztomHz accepts valid refresh rates", "[refresh_rate]") {
	REQUIRE(TryConvertRefreshRateHztomHz(0) == 0);
	REQUIRE(TryConvertRefreshRateHztomHz(1) == 1'000);
	REQUIRE(TryConvertRefreshRateHztomHz(60) == 60'000);
	REQUIRE(TryConvertRefreshRateHztomHz(120) == 120'000);
	REQUIRE(TryConvertRefreshRateHztomHz(144) == 144'000);
	REQUIRE(TryConvertRefreshRateHztomHz(240) == 240'000);
	REQUIRE(TryConvertRefreshRateHztomHz(360) == 360'000);
	REQUIRE(TryConvertRefreshRateHztomHz(480) == 480'000);
	REQUIRE(TryConvertRefreshRateHztomHz(540) == 540'000);
	REQUIRE(TryConvertRefreshRateHztomHz(750) == 750'000);
	REQUIRE(TryConvertRefreshRateHztomHz(kMaxRefreshRateHz) == kMaxRefreshRateHz * 1'000);

	for ( int32_t nHz : { 1, 60, 120, 240, 360, 480, 540, 1'000 } )
	{
		auto omHz = TryConvertRefreshRateHztomHz( nHz );
		REQUIRE(omHz.has_value());
		REQUIRE(ConvertmHzToHz(*omHz) == nHz);
		const uint32_t uCycleNs = mHzToRefreshCycle(*omHz);
		REQUIRE(uCycleNs >= 1'000'000u);
		REQUIRE(RefreshCycleTomHz(static_cast<int32_t>(uCycleNs)) == static_cast<uint32_t>(*omHz));
	}
}

TEST_CASE("TryConvertRefreshRateHztomHz rejects negative and out-of-range refresh rates", "[refresh_rate]") {
	REQUIRE_FALSE(TryConvertRefreshRateHztomHz(-1).has_value());
	REQUIRE_FALSE(TryConvertRefreshRateHztomHz(-60).has_value());
	REQUIRE_FALSE(TryConvertRefreshRateHztomHz(std::numeric_limits<int32_t>::min()).has_value());

	REQUIRE_FALSE(TryConvertRefreshRateHztomHz(kMaxRefreshRateHz + 1).has_value());
	REQUIRE_FALSE(TryConvertRefreshRateHztomHz(10'000).has_value());
	// Values above INT32_MAX / 1000 would overflow signed int32 in ConvertHztomHz.
	REQUIRE_FALSE(TryConvertRefreshRateHztomHz(2'147'484).has_value());
	REQUIRE_FALSE(TryConvertRefreshRateHztomHz(5'000'000).has_value());
	REQUIRE_FALSE(TryConvertRefreshRateHztomHz(std::numeric_limits<int32_t>::max()).has_value());
}
