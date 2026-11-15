/*
 * ScreenDamageTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "client/render/ScreenDamage.h"
#include "render/Canvas.h"
#ifdef VCMI_SDL3
#include <SDL3/SDL.h>
#else
#include <SDL.h>
#endif

TEST(ScreenDamageTest, BoundsClipUnionResizeAndUnknownWrites)
{
	ScreenDamage damage;
	damage.resize(100, 80);
	ASSERT_TRUE(damage.consume());
	damage.add(-4, 7, 10, 5);
	auto region = damage.consume();
	ASSERT_TRUE(region);
	EXPECT_EQ(region->x, 0); EXPECT_EQ(region->y, 7);
	EXPECT_EQ(region->w, 6); EXPECT_EQ(region->h, 5);
	EXPECT_FALSE(damage.consume());
	damage.add(100, 0, 2, 2);
	EXPECT_FALSE(damage.consume());
	damage.add(2, 3, 3, 4); damage.add(7, 8, 9, 10);
	region = damage.consume();
	ASSERT_TRUE(region);
	EXPECT_EQ(region->x, 2); EXPECT_EQ(region->y, 3);
	EXPECT_EQ(region->w, 14); EXPECT_EQ(region->h, 15);
	damage.invalidate(); region = damage.consume();
	EXPECT_EQ(region->w, 100); EXPECT_EQ(region->h, 80);
	damage.resize(7, 9); region = damage.consume();
	EXPECT_EQ(region->w, 7); EXPECT_EQ(region->h, 9);
}

TEST(ScreenDamageTest, EveryClippedWriteRemainsInsideTheUploadRegion)
{
	ScreenDamage damage;
	damage.resize(71, 53); damage.consume();
	std::mt19937 random(123456);
	for(int frame = 0; frame < 100; ++frame)
	{
		std::array<bool, 71 * 53> changed{};
		for(int write = 0; write < 17; ++write)
		{
			const int x = int(random() % 100) - 20, y = int(random() % 80) - 20;
			const int w = int(random() % 20), h = int(random() % 20);
			damage.add(x, y, w, h);
			for(int yy = std::max(0,y); yy < std::min(53,y+h); ++yy)
				for(int xx = std::max(0,x); xx < std::min(71,x+w); ++xx) changed[yy*71+xx] = true;
		}
		const auto region = damage.consume();
		for(int y = 0; y < 53; ++y) for(int x = 0; x < 71; ++x)
			if(changed[y*71+x])
			{
				ASSERT_TRUE(region && x >= region->x && y >= region->y
					&& x < region->x + region->w && y < region->y + region->h);
			}
	}
}

TEST(ScreenDamageTest, CanvasCopiesAndSubcanvasesSharePhysicalDamageAndPreservePixels)
{
#ifdef VCMI_SDL3
	auto * surface = SDL_CreateSurface(64, 64, SDL_PIXELFORMAT_ARGB8888);
#else
	auto * surface = SDL_CreateRGBSurfaceWithFormat(0, 64, 64, 32, SDL_PIXELFORMAT_ARGB8888);
#endif
	ASSERT_NE(surface, nullptr);
	auto damage = std::make_shared<ScreenDamage>();
	damage->resize(64,64); damage->consume();
	{
		auto canvas = Canvas::createFromSurface(surface, CanvasScalingPolicy::IGNORE, damage);
		Canvas subcanvas(canvas, Rect(10,12,20,20));
		subcanvas.drawColor(Rect(2,3,4,5), ColorRGBA(10, 20, 30, 255));
		const auto region = damage->consume();
		ASSERT_TRUE(region);
		EXPECT_EQ(region->x, 12); EXPECT_EQ(region->y, 15);
		EXPECT_EQ(region->w, 4); EXPECT_EQ(region->h, 5);
		EXPECT_EQ(canvas.getPixel({12,15}), ColorRGBA(10,20,30,255));
		canvas.applyGrayscale(); // Bounds are not declared by this operation: full fallback.
		const auto unknown = damage->consume();
		ASSERT_TRUE(unknown); EXPECT_EQ(unknown->w,64); EXPECT_EQ(unknown->h,64);
	}
#ifdef VCMI_SDL3
	SDL_DestroySurface(surface);
#else
	SDL_FreeSurface(surface);
#endif
}
