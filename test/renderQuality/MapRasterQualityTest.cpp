/*
 * MapRasterQualityTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "client/mapView/MapRasterQuality.h"

TEST(MapRasterQualityTest, AutoRestoresAtMost64UnchangedReducedTilesPerFrame)
{
	RenderingQuality quality;
	MapRasterQuality raster;
	for(int frame = 0; frame < 3; ++frame)
	{
		raster.begin(quality, 2);
		int repaints = 0;
		for(int tile = 0; tile < 256; ++tile)
			repaints += raster.repaintCachedTile(true);
		EXPECT_EQ(repaints, 64);
		EXPECT_FALSE(raster.repaintCachedTile(false));
	}
}

TEST(MapRasterQualityTest, EconomyKeepsExistingHighQualityTilesAndDoesNotRestoreReducedTiles)
{
	RenderingQuality quality;
	quality.update(RenderingQuality::Mode::Economy, {}, {}, {});
	MapRasterQuality raster;
	raster.begin(quality, 2);
	EXPECT_TRUE(raster.reduced());
	EXPECT_FALSE(raster.repaintCachedTile(false));
	EXPECT_FALSE(raster.repaintCachedTile(true));
}

TEST(MapRasterQualityTest, FullRestoresAllReducedTilesImmediatelyAndScaleOneNeedsNoReduction)
{
	RenderingQuality quality;
	quality.update(RenderingQuality::Mode::Full, {}, {}, {});
	MapRasterQuality raster;
	raster.begin(quality, 2);
	for(int tile = 0; tile < 1024; ++tile)
		EXPECT_TRUE(raster.repaintCachedTile(true));
	quality.update(RenderingQuality::Mode::Economy, {}, {}, {});
	raster.begin(quality, 1);
	EXPECT_FALSE(raster.reduced());
}
