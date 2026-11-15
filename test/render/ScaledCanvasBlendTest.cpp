/*
 * ScaledCanvasBlendTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#ifdef VCMI_SDL3
#include "render/Canvas.h"
#include "render/GpuResources.h"
#include "lib/ScopeGuard.h"
#include <SDL3/SDL.h>

TEST(ScaledCanvasBlendTest, SoftwareRenderTargetPreservesLabelsAcrossTransparentScaledBatches)
{
	auto & resources = GpuResources::get();
	ASSERT_EQ(resources.renderer(), nullptr);
	SDL_Surface * framebuffer = SDL_CreateSurface(32, 32, SDL_PIXELFORMAT_ARGB8888);
	ASSERT_NE(framebuffer, nullptr);
	SDL_Texture * texture = nullptr;
	SDL_Surface * result = nullptr;
	auto cleanup = vstd::makeScopeGuard([&]
	{
		SDL_DestroySurface(result);
		SDL_DestroyTexture(texture);
		resources.destroyRenderer();
		SDL_DestroySurface(framebuffer);
	});
	resources.setRenderer(SDL_CreateSoftwareRenderer(framebuffer));
	ASSERT_NE(resources.renderer(), nullptr);
	texture = SDL_CreateTexture(resources.renderer(), SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, 32, 32);
	ASSERT_NE(texture, nullptr);
	{
		auto target = Canvas::createFromRenderTarget(texture, Point(32,32), CanvasScalingPolicy::IGNORE);
		target.drawColor(Rect(0,0,32,32), ColorRGBA(10,20,30,255));
		target.drawColor(Rect(1,1,1,1), ColorRGBA(255,255,255,255)); // Full-resolution amount label.
		Canvas batch(Point(16,16), CanvasScalingPolicy::IGNORE);
		batch.applyTransparency(true);
		batch.drawColor(Rect(0,0,16,16), ColorRGBA(0,0,0,0));
		batch.drawColor(Rect(4,4,1,1), ColorRGBA(200,10,20,255));
		target.drawScaled(batch, Point(0,0), Point(32,32));
		result = SDL_RenderReadPixels(resources.renderer(), nullptr);
		ASSERT_NE(result, nullptr);
		uint8_t r,g,b,a;
		ASSERT_TRUE(SDL_ReadSurfacePixel(result,1,1,&r,&g,&b,&a));
		EXPECT_EQ(r,255); EXPECT_EQ(g,255); EXPECT_EQ(b,255); EXPECT_EQ(a,255);
		ASSERT_TRUE(SDL_ReadSurfacePixel(result,8,8,&r,&g,&b,&a));
		EXPECT_EQ(r,200); EXPECT_EQ(g,10); EXPECT_EQ(b,20); EXPECT_EQ(a,255);
	}
}

TEST(ScaledCanvasBlendTest, MetalRenderTargetPreservesLabelsAndClearsScaledTransparentBatches)
{
	const char * optIn = SDL_getenv("VCMI_TEST_SDL3_METAL_GPU");
	if(!optIn || std::string(optIn) != "1")
		GTEST_SKIP() << "Set VCMI_TEST_SDL3_METAL_GPU=1 to run the Cocoa/Metal renderer check";

	auto & resources = GpuResources::get();
	ASSERT_EQ(resources.renderer(), nullptr);
	const char * videoDriverOverride = SDL_getenv("SDL_VIDEODRIVER");
	if(videoDriverOverride)
	{
		ASSERT_STREQ(videoDriverOverride, "cocoa") << "Set SDL_VIDEODRIVER=cocoa for the opt-in GPU check";
	}
	const char * previousVideoHintValue = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);
	const std::optional<std::string> previousVideoHint = previousVideoHintValue ? std::optional<std::string>(previousVideoHintValue) : std::nullopt;

	SDL_Window * window = nullptr;
	SDL_Texture * texture = nullptr;
	bool videoInitialized = false;
	bool videoHintModified = false;
	auto cleanup = vstd::makeScopeGuard([&]
	{
		SDL_DestroyTexture(texture);
		resources.destroyRenderer();
		SDL_DestroyWindow(window);
		if(videoInitialized)
			SDL_QuitSubSystem(SDL_INIT_VIDEO);
		if(videoHintModified)
		{
			if(previousVideoHint)
				SDL_SetHint(SDL_HINT_VIDEO_DRIVER, previousVideoHint->c_str());
			else
				SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
		}
	});

	if(!videoDriverOverride)
	{
		ASSERT_TRUE(SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "cocoa")) << SDL_GetError();
		videoHintModified = true;
	}
	ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_VIDEO)) << SDL_GetError();
	videoInitialized = true;
	ASSERT_STREQ(SDL_GetCurrentVideoDriver(), "cocoa");
	window = SDL_CreateWindow("VCMI Canvas Metal test", 32, 32, SDL_WINDOW_HIDDEN);
	ASSERT_NE(window, nullptr) << SDL_GetError();
	resources.setRenderer(SDL_CreateRenderer(window, "metal"));
	ASSERT_NE(resources.renderer(), nullptr) << "SDL Metal renderer unavailable: " << SDL_GetError();
	ASSERT_STREQ(SDL_GetRendererName(resources.renderer()), "metal");
	GTEST_LOG_(INFO) << "Scaled canvas GPU check uses SDL renderer " << SDL_GetRendererName(resources.renderer());

	texture = SDL_CreateTexture(resources.renderer(), SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, 32, 32);
	ASSERT_NE(texture, nullptr) << SDL_GetError();
	const ColorRGBA base(10,20,30,255);
	const ColorRGBA shadow(200,10,20,255);
	const ColorRGBA translucentShadow(128,128,128,128);
	const Point targetSizes[] = {Point(32,32), Point(16,16), Point(32,32), Point(16,16)};
	const Point shadowPositions[] = {Point(2,2), Point(6,5), Point(10,8), Point(3,11)};
	const Point translucentShadowPositions[] = {Point(8,2), Point(9,8), Point(12,4), Point(7,13)};
	const Point labelOverlayPosition(1,1);
	const auto blendedChannel = [](uint8_t source, uint8_t destination, uint8_t alpha)
	{
		return (source * alpha + destination * (255 - alpha) + 127) / 255;
	};

	{
		auto target = Canvas::createFromRenderTarget(texture, Point(32,32), CanvasScalingPolicy::IGNORE);
		Canvas batch(Point(16,16), CanvasScalingPolicy::IGNORE);
		batch.applyTransparency(true);

		for(size_t pass = 0; pass < std::size(targetSizes); ++pass)
		{
			target.drawColor(Rect(0,0,32,32), base);
			target.drawColor(Rect(1,1,1,1), ColorRGBA(255,255,255,255));
			batch.drawColor(Rect(0,0,16,16), ColorRGBA(0,0,0,0));
			batch.drawColor(Rect(shadowPositions[pass].x, shadowPositions[pass].y, 1, 1), shadow);
			batch.drawColor(Rect(translucentShadowPositions[pass].x, translucentShadowPositions[pass].y, 1, 1), translucentShadow);
			batch.drawColor(Rect(labelOverlayPosition.x, labelOverlayPosition.y, 1, 1), translucentShadow);
			target.drawScaled(batch, Point(0,0), targetSizes[pass]);

			const Point blendedShadowPosition(
				translucentShadowPositions[pass].x * targetSizes[pass].x / 16,
				translucentShadowPositions[pass].y * targetSizes[pass].y / 16);
			const ColorRGBA blendedShadowPixel = target.getPixel(blendedShadowPosition);
			EXPECT_NEAR(blendedShadowPixel.r, blendedChannel(translucentShadow.r, base.r, translucentShadow.a), 1);
			EXPECT_NEAR(blendedShadowPixel.g, blendedChannel(translucentShadow.g, base.g, translucentShadow.a), 1);
			EXPECT_NEAR(blendedShadowPixel.b, blendedChannel(translucentShadow.b, base.b, translucentShadow.a), 1);
			EXPECT_EQ(blendedShadowPixel.a, 255);

			const Point blendedLabelPosition(
				labelOverlayPosition.x * targetSizes[pass].x / 16,
				labelOverlayPosition.y * targetSizes[pass].y / 16);
			const ColorRGBA blendedLabelPixel = target.getPixel(blendedLabelPosition);
			const bool overlapsAmountLabel = blendedLabelPosition.x == 1 && blendedLabelPosition.y == 1;
			const ColorRGBA labelOverlayUnderlay = overlapsAmountLabel ? ColorRGBA(255,255,255,255) : base;
			EXPECT_NEAR(blendedLabelPixel.r, blendedChannel(translucentShadow.r, labelOverlayUnderlay.r, translucentShadow.a), 1);
			EXPECT_NEAR(blendedLabelPixel.g, blendedChannel(translucentShadow.g, labelOverlayUnderlay.g, translucentShadow.a), 1);
			EXPECT_NEAR(blendedLabelPixel.b, blendedChannel(translucentShadow.b, labelOverlayUnderlay.b, translucentShadow.a), 1);
			EXPECT_EQ(blendedLabelPixel.a, 255);

			// This full-resolution layer must stay crisp above the translucent shadow.
			target.drawColor(Rect(1,1,1,1), ColorRGBA(255,255,255,255));
			const ColorRGBA amountLabel = target.getPixel(Point(1,1));
			EXPECT_EQ(amountLabel.r, 255);
			EXPECT_EQ(amountLabel.g, 255);
			EXPECT_EQ(amountLabel.b, 255);
			EXPECT_EQ(amountLabel.a, 255);

			const int shadowX = shadowPositions[pass].x * targetSizes[pass].x / 16;
			const int shadowY = shadowPositions[pass].y * targetSizes[pass].y / 16;
			const ColorRGBA visibleShadow = target.getPixel(Point(shadowX, shadowY));
			EXPECT_EQ(visibleShadow.r, shadow.r);
			EXPECT_EQ(visibleShadow.g, shadow.g);
			EXPECT_EQ(visibleShadow.b, shadow.b);
			EXPECT_EQ(visibleShadow.a, shadow.a);

			if(pass > 0)
			{
				const int oldShadowX = shadowPositions[pass - 1].x * targetSizes[pass - 1].x / 16;
				const int oldShadowY = shadowPositions[pass - 1].y * targetSizes[pass - 1].y / 16;
				const ColorRGBA clearedShadow = target.getPixel(Point(oldShadowX, oldShadowY));
				EXPECT_EQ(clearedShadow.r, base.r);
				EXPECT_EQ(clearedShadow.g, base.g);
				EXPECT_EQ(clearedShadow.b, base.b);
				EXPECT_EQ(clearedShadow.a, base.a);

				const int oldTranslucentX = translucentShadowPositions[pass - 1].x * targetSizes[pass - 1].x / 16;
				const int oldTranslucentY = translucentShadowPositions[pass - 1].y * targetSizes[pass - 1].y / 16;
				const ColorRGBA clearedTranslucentShadow = target.getPixel(Point(oldTranslucentX, oldTranslucentY));
				EXPECT_EQ(clearedTranslucentShadow.r, base.r);
				EXPECT_EQ(clearedTranslucentShadow.g, base.g);
				EXPECT_EQ(clearedTranslucentShadow.b, base.b);
				EXPECT_EQ(clearedTranslucentShadow.a, base.a);
			}

			if(targetSizes[pass].x < 32)
			{
				const ColorRGBA clearedArea = target.getPixel(Point(31,31));
				EXPECT_EQ(clearedArea.r, base.r);
				EXPECT_EQ(clearedArea.g, base.g);
				EXPECT_EQ(clearedArea.b, base.b);
				EXPECT_EQ(clearedArea.a, base.a);
			}
		}
	}
}
#endif
