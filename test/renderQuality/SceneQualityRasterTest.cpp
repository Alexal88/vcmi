/*
 * SceneQualityRasterTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "client/GameEngine.h"
#include "client/render/SceneQualityRaster.h"
#include "lib/CConfigHandler.h"
#include "render/IScreenHandler.h"

namespace
{
class SceneQualityRasterTest : public testing::Test
{
protected:
	JsonNode previousVideo;
	void SetUp() override
	{
		previousVideo = settings["video"];
		{
			Settings video = settings.write["video"];
			video["driver"].String() = "software";
			video["cursor"].String() = "software";
			video["resolution"]["width"].Integer() = 800;
			video["resolution"]["height"].Integer() = 600;
			video["resolution"]["scaling"].Integer() = 100;
			video["upscalingFilter"].String() = "xbrz2";
		}
		ENGINE = std::make_unique<GameEngine>();
		ASSERT_EQ(ENGINE->screenHandler().getScalingFactor(), 2);
	}
	void TearDown() override
	{
		ENGINE.reset();
		Settings video = settings.write["video"];
		video->Struct() = previousVideo.Struct();
	}
};
}

TEST_F(SceneQualityRasterTest, NormalReturnsOriginalCanvasAndKeepsAllPhysicalPixels)
{
	Canvas target(Point(32, 32), CanvasScalingPolicy::AUTO);
	SceneQualityRaster raster;
	EXPECT_EQ(&raster.begin(target, Point(32, 32), false), &target);
	EXPECT_FALSE(raster.active());
	target.drawColor(Rect(0, 0, 32, 32), ColorRGBA(20, 40, 60, 255));
	raster.flush(target, Point(32, 32));
	EXPECT_EQ(target.getRenderArea().dimensions(), Point(64, 64));
	for(int y = 0; y < 64; ++y)
		for(int x = 0; x < 64; ++x)
			EXPECT_EQ(target.getPixel({x, y}), ColorRGBA(20, 40, 60, 255));
}

TEST_F(SceneQualityRasterTest, MapTileUsesNativeScratchAndRestoresOriginalDestinationAtBoundary)
{
	Canvas target(Point(32, 32), CanvasScalingPolicy::AUTO);
	SceneQualityRaster raster;
	auto & native = raster.begin(target, Point(32, 32), true);
	EXPECT_TRUE(raster.active());
	EXPECT_EQ(native.getScalingFactor(), 1);
	EXPECT_EQ(native.getRenderArea().dimensions(), Point(32, 32));
	native.drawColor(Rect(0, 0, 32, 32), ColorRGBA(80, 60, 40, 255));
	raster.flush(target, Point(32, 32));
	EXPECT_EQ(target.getPixel({20, 20}), ColorRGBA(80, 60, 40, 255));
	EXPECT_EQ(&raster.begin(target, Point(32, 32), false), &target);
	EXPECT_FALSE(raster.active());
	EXPECT_EQ(target.getRenderArea().dimensions(), Point(64, 64));
}

TEST_F(SceneQualityRasterTest, BattleFlushPreservesFullResolutionLabelAndSubsequentEffectOrdering)
{
	Canvas target(Point(32, 32), CanvasScalingPolicy::AUTO);
	SceneQualityRaster raster;
	auto & scene = raster.begin(target, Point(32, 32), true);
	scene.drawColor(Rect(0, 0, 32, 32), ColorRGBA(10, 20, 30, 255));
	raster.flush(target, Point(32, 32));
	// One-physical-pixel labels use the full destination between scene batches.
	target.drawPoint(Point(4, 4), ColorRGBA(255, 255, 255, 255));
	target.drawPoint(Point(12, 12), ColorRGBA(255, 255, 255, 255));
	raster.scene(target).drawColor(Rect(10, 10, 4, 4), ColorRGBA(180, 20, 40, 255));
	raster.flush(target, Point(32, 32));
	EXPECT_EQ(target.getPixel({8, 8}), ColorRGBA(255, 255, 255, 255));
	EXPECT_EQ(target.getPixel({9, 8}), ColorRGBA(10, 20, 30, 255));
	EXPECT_EQ(target.getPixel({24, 24}), ColorRGBA(180, 20, 40, 255));
	raster.flush(target, Point(32, 32));
	EXPECT_EQ(target.getPixel({8, 8}), ColorRGBA(255, 255, 255, 255));
}

TEST_F(SceneQualityRasterTest, ScratchResizeClearsOldSceneAndDoesNotPaintBeyondNewBounds)
{
	Canvas target(Point(32, 32), CanvasScalingPolicy::AUTO);
	target.drawColor(Rect(0, 0, 32, 32), ColorRGBA(10, 20, 30, 255));
	SceneQualityRaster raster;
	raster.begin(target, Point(32, 32), true).drawColor(Rect(0, 0, 32, 32), ColorRGBA(60, 80, 100, 255));
	auto & smaller = raster.begin(target, Point(16, 16), true);
	EXPECT_EQ(smaller.getRenderArea().dimensions(), Point(16, 16));
	smaller.drawColor(Rect(0, 0, 16, 16), ColorRGBA(100, 80, 60, 255));
	raster.flush(target, Point(16, 16));
	EXPECT_EQ(target.getPixel({15, 15}), ColorRGBA(100, 80, 60, 255));
	EXPECT_EQ(target.getPixel({40, 40}), ColorRGBA(10, 20, 30, 255));
}
