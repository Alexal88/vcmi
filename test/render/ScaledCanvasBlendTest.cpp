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
#endif
