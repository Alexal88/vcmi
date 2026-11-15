/*
 * ScaleFallbackTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"

#include "client/render/ScaledImageFallback.h"

namespace test
{

TEST(ScaleFallbackTest, SkipsRequestedScaleAfterItsInitialLookupMisses)
{
	std::vector<int8_t> probes;
	auto loadImage = [&probes](int8_t scale) -> std::optional<int8_t>
	{
		probes.push_back(scale);
		if (scale == 2)
			return scale;
		return std::nullopt;
	};

	EXPECT_FALSE(loadImage(3));
	auto result = ScaledImageFallback::find(3, true, loadImage);

	ASSERT_TRUE(result);
	EXPECT_EQ(result->first, 2);
	EXPECT_EQ(result->second, 2);
	EXPECT_THAT(probes, testing::ElementsAre(3, 4, 2));
}

TEST(ScaleFallbackTest, PreservesLargestAvailablePreScaledVariant)
{
	std::vector<int8_t> probes;
	auto loadImage = [&probes](int8_t scale) -> std::optional<int8_t>
	{
		probes.push_back(scale);
		if (scale == 4 || scale == 2)
			return scale;
		return std::nullopt;
	};

	EXPECT_FALSE(loadImage(3));
	auto result = ScaledImageFallback::find(3, true, loadImage);

	ASSERT_TRUE(result);
	EXPECT_EQ(result->first, 4);
	EXPECT_THAT(probes, testing::ElementsAre(3, 4));
}

TEST(ScaleFallbackTest, KeepsOneXOnlyForOptionalImages)
{
	std::vector<int8_t> probes;
	auto loadImage = [&probes](int8_t scale) -> std::optional<int8_t>
	{
		probes.push_back(scale);
		if (scale == 1)
			return scale;
		return std::nullopt;
	};

	EXPECT_FALSE(loadImage(3));
	auto optionalResult = ScaledImageFallback::find(3, true, loadImage);

	ASSERT_TRUE(optionalResult);
	EXPECT_EQ(optionalResult->first, 1);
	EXPECT_THAT(probes, testing::ElementsAre(3, 4, 2, 1));

	probes.clear();
	EXPECT_FALSE(loadImage(3));
	auto requiredResult = ScaledImageFallback::find(3, false, loadImage);

	EXPECT_FALSE(requiredResult);
	EXPECT_THAT(probes, testing::ElementsAre(3, 4, 2));
}

}
