/*
 * AsyncImageAccountingTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "client/GameEngine.h"
#include "client/render/MemoryBudgetedCache.h"
#include "lib/AsyncRunner.h"
#include "lib/CConfigHandler.h"
#include "lib/ScopeGuard.h"
#include "render/Canvas.h"
#include "render/IScreenHandler.h"
#include "render/ScalableImage.h"
#include "render/SDLImage.h"

#include <future>
#include <tbb/global_control.h>

#ifdef VCMI_SDL3
#include <SDL3/SDL.h>
#else
#include <SDL.h>
#endif

namespace
{
class AsyncImageAccountingTest : public testing::Test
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
			video["asyncUpscaling"].Bool() = true;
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

TEST_F(AsyncImageAccountingTest, CacheMeasuresPendingRealUpscaleAndRemeasuresCompletedSurface)
{
	// One background worker stays behind a gate while real image upscales are queued.
	tbb::global_control limit(tbb::global_control::max_allowed_parallelism, 2);
	std::promise<void> entered, resume;
	auto enteredFuture = entered.get_future();
	auto resumeFuture = resume.get_future().share();
	bool released = false;
	auto unblock = vstd::makeScopeGuard([&]
	{
		if(!released)
			resume.set_value();
		ENGINE->async().wait();
	});
	ENGINE->async().run([&]
	{
		entered.set_value();
		resumeFuture.wait();
	});
	ASSERT_EQ(enteredFuture.wait_for(std::chrono::seconds(3)), std::future_status::ready);

#ifdef VCMI_SDL3
	auto * surface = SDL_CreateSurface(16, 16, SDL_PIXELFORMAT_ARGB8888);
#else
	auto * surface = SDL_CreateRGBSurfaceWithFormat(0, 16, 16, 32, SDL_PIXELFORMAT_ARGB8888);
#endif
	ASSERT_NE(surface, nullptr);
	auto freeSurface = vstd::makeScopeGuard([&]
	{
#ifdef VCMI_SDL3
		SDL_DestroySurface(surface);
#else
		SDL_FreeSurface(surface);
#endif
	});
	Canvas::createFromSurface(surface, CanvasScalingPolicy::IGNORE).drawColor(Rect(0, 0, 16, 16), ColorRGBA(20, 40, 60, 255));
	auto base = std::make_shared<SDLImageShared>(surface);
	auto pending = base->scaleInteger(2, nullptr, EImageBlitMode::OPAQUE);
	ASSERT_TRUE(pending->isLoading());
	EXPECT_EQ(pending->bytesUsed(), sizeof(SDLImageShared));
	SharedImageLocator locator;
	locator.layer = EImageBlitMode::OPAQUE;
	auto image = std::make_shared<ScalableImageShared>(locator, base);
	MemoryBudgetedCache cache;
	cache.setBudget(1024 * 1024);
	EXPECT_NO_THROW(cache.store(AnimationPath::builtin("async-accounting"), image));
	size_t before = 0;
	ASSERT_NO_THROW(before = image->bytesUsed());
	EXPECT_EQ(before, sizeof(ScalableImageShared) + base->bytesUsed() + sizeof(SDLImageShared));

	released = true;
	resume.set_value();
	ENGINE->async().wait();
	EXPECT_FALSE(pending->isLoading());
	EXPECT_GT(pending->bytesUsed(), sizeof(SDLImageShared));
	const size_t complete = image->bytesUsed();
	EXPECT_GT(complete, before);
	cache.refresh();
	image.reset();
	EXPECT_EQ(cache.reclaimIdle(), complete);
}
