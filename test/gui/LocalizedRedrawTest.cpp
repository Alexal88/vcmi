/*
 * LocalizedRedrawTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "client/GameEngine.h"
#include "client/gui/CIntObject.h"
#include "client/gui/WindowHandler.h"
#include "render/Canvas.h"
#include "render/IScreenHandler.h"
#include "lib/CConfigHandler.h"
#include "lib/memory/MemoryBudget.h"
#include "events/InputHandler.h"
#ifdef VCMI_SDL3
#include <SDL3/SDL.h>
#else
#include <SDL.h>
#endif

namespace
{
class PaintBox final : public CIntObject
{
public:
	ColorRGBA color;
	int paints = 0;
	std::function<void()> afterPaint;
	PaintBox(const Rect & bounds, ColorRGBA value) : color(value) { pos = bounds; }
	void show(Canvas &) override {}
	void showAll(Canvas & target) override
	{
		++paints;
		target.drawColor(pos, color);
		CIntObject::showAll(target);
		auto callback = std::move(afterPaint);
		if(callback) callback();
	}
};

class TranslucentOverlay final : public IShowActivatable
{
public:
	void activate() override {}
	void deactivate() override {}
	void redraw() override {}
	void show(Canvas &) override {}
	void showAll(Canvas & target) override { target.drawColorBlended(Rect(16, 16, 32, 32), ColorRGBA(240, 210, 10, 128)); }
	bool isPopupWindow() const override { return false; }
	void onScreenResize() override {}
};

class LocalizedRedrawTest : public ::testing::Test
{
protected:
	std::shared_ptr<PaintBox> window;
	std::shared_ptr<PaintBox> widget;
	void SetUp() override
	{
		{
			Settings video = settings.write["video"];
			video["driver"].String() = "software";
			video["cursor"].String() = "software";
			video["resolution"]["width"].Integer() = 800;
			video["resolution"]["height"].Integer() = 600;
			video["resolution"]["scaling"].Integer() = 100;
		}
		ENGINE = std::make_unique<GameEngine>();
		window = std::make_shared<PaintBox>(Rect(0, 0, 64, 64), ColorRGBA(10, 20, 180, 255));
		widget = std::make_shared<PaintBox>(Rect(20, 20, 8, 8), ColorRGBA(180, 20, 10, 255));
		window->addChild(widget.get(), false);
		ENGINE->windows().attachAll({window});
		ENGINE->windows().setOverlay(std::make_shared<TranslucentOverlay>());
		ENGINE->windows().simpleRedraw();
	}
	void TearDown() override
	{
		ENGINE->windows().setOverlay(nullptr);
		ENGINE->windows().clear();
		widget.reset();
		window.reset();
		ENGINE.reset();
	}
	std::vector<ColorRGBA> pixels() const
	{
		auto canvas = ENGINE->screenHandler().getScreenCanvas();
		std::vector<ColorRGBA> result;
		for(int y=0;y<64;++y) for(int x=0;x<64;++x) result.push_back(canvas.getPixel({x,y}));
		return result;
	}
};
}

TEST_F(LocalizedRedrawTest, DeferredWidgetRefreshMatchesFullCompositionWithTranslucentOverlay)
{
	widget->color = ColorRGBA(10, 180, 20, 255);
	ENGINE->windows().requestRedraw(widget.get());
	ENGINE->windows().simpleRedraw();
	const auto deferred = pixels();
	ENGINE->windows().totalRedraw();
	ENGINE->windows().simpleRedraw();
	const auto reference = pixels();
	int differences = 0;
	for(size_t i=0;i<reference.size();++i) if(deferred[i] != reference[i]) ++differences;
	EXPECT_EQ(differences, 0);
}

TEST_F(LocalizedRedrawTest, InvalidationDuringPaintSurvivesUntilNextFrame)
{
	window->afterPaint = [] { ENGINE->windows().totalRedraw(); };
	ENGINE->windows().totalRedraw();
	ENGINE->windows().simpleRedraw();
	const int paints = window->paints;
	ENGINE->windows().simpleRedraw();
	EXPECT_EQ(window->paints, paints + 1);
}

TEST_F(LocalizedRedrawTest, CallbackBatchCoalescesRepeatedAndNestedInvalidations)
{
	widget->activate();
	const int before = widget->paints;
	{
		WindowHandler::RedrawBatch outer(ENGINE->windows());
		for(int i = 0; i < 10; ++i)
		{
			WindowHandler::RedrawBatch inner(ENGINE->windows());
			widget->redraw();
		}
		EXPECT_EQ(widget->paints, before);
	}
	ENGINE->windows().simpleRedraw();
	EXPECT_EQ(widget->paints, before + 1);
	widget->deactivate();
}

TEST_F(LocalizedRedrawTest, DestroyedPendingWidgetDoesNotScheduleExtraComposition)
{
	auto temporary = std::make_unique<PaintBox>(Rect(0, 0, 1, 1), ColorRGBA(0, 0, 0, 255));
	ENGINE->windows().requestRedraw(temporary.get());
	temporary.reset();
	const int before = window->paints;
	ENGINE->windows().simpleRedraw();
	EXPECT_EQ(window->paints, before);
}


TEST_F(LocalizedRedrawTest, NativeMemoryWarningReachesTheProcessBudget)
{
	auto & budget = MemoryBudget::instance();
	const auto before = budget.observe();
#ifdef VCMI_SDL3
	SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
#else
	SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
#endif
	SDL_Event event{};
#ifdef VCMI_SDL3
	event.type = SDL_EVENT_LOW_MEMORY;
	ASSERT_TRUE(SDL_PushEvent(&event));
#else
	event.type = SDL_APP_LOWMEMORY;
	ASSERT_EQ(SDL_PushEvent(&event), 1);
#endif
	ENGINE->input().fetchEvents();
	const auto after = budget.observe();
	EXPECT_TRUE(after.pressureWarning);
	EXPECT_EQ(after.warningEpoch, before.warningEpoch + 1);
	budget.acknowledgePressureWarning(after.warningEpoch);
}
