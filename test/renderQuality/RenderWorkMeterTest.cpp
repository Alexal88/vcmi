/*
 * RenderWorkMeterTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "client/render/RenderWorkMeter.h"

namespace
{
using namespace std::chrono_literals;
class RenderWorkMeterTest : public testing::Test
{
protected:
	std::optional<std::chrono::nanoseconds> cpu{0ns};
	RenderWorkMeter meter{[this] { return cpu; }};
	void spend(std::chrono::nanoseconds value) { *cpu += value; }
};
}

TEST_F(RenderWorkMeterTest, IncludesTimerTilePreparationAndPaintWhileExcludingOtherFrameCpu)
{
	meter.beginFrame();
	spend(30ms); // Event/AI work before tile preparation.
	{
		auto tilePreparation = meter.measure();
		spend(12ms);
	}
	spend(80ms); // Autosave or unrelated event callbacks.
	{
		auto paintAndUpload = meter.measure();
		spend(3ms);
	}
	spend(100ms); // Presentation/pacing after painting.
	ASSERT_TRUE(meter.work());
	EXPECT_EQ(*meter.work(), 15ms);
}

TEST_F(RenderWorkMeterTest, NestedTilePreparationIsCountedOnceWithinPainting)
{
	meter.beginFrame();
	{
		auto paint = meter.measure();
		spend(2ms);
		{
			auto tilePreparation = meter.measure();
			spend(5ms);
		}
		spend(3ms);
	}
	ASSERT_TRUE(meter.work());
	EXPECT_EQ(*meter.work(), 10ms);
}

TEST_F(RenderWorkMeterTest, UnknownBackwardAndMissingMeasurementsCannotProveHealthyRendering)
{
	meter.beginFrame();
	EXPECT_FALSE(meter.work());
	{
		auto work = meter.measure();
		cpu.reset();
	}
	EXPECT_FALSE(meter.work());
	cpu = 10ms;
	meter.beginFrame();
	{
		auto work = meter.measure();
		cpu = 5ms;
	}
	EXPECT_FALSE(meter.work());
	meter.beginFrame();
	{
		auto work = meter.measure();
		spend(2ms);
	}
	ASSERT_TRUE(meter.work());
	EXPECT_EQ(*meter.work(), 2ms);
}

TEST_F(RenderWorkMeterTest, UnwindingClosesTheMeasuredScope)
{
	meter.beginFrame();
	try
	{
		auto work = meter.measure();
		spend(7ms);
		throw std::runtime_error("Interrupted rendering");
	}
	catch(const std::runtime_error & error)
	{
		EXPECT_STREQ(error.what(), "Interrupted rendering");
	}
	spend(80ms);
	{
		auto work = meter.measure();
		spend(2ms);
	}
	ASSERT_TRUE(meter.work());
	EXPECT_EQ(*meter.work(), 9ms);
}

TEST_F(RenderWorkMeterTest, TimerPreparationContributesToTheExistingQualityPressureInput)
{
	RenderingQuality quality({100ms, 30ms, 3, 60ms, 200ms, 40ms});
	auto now = RenderingQuality::Clock::time_point{} + 1s;
	for(int frame = 0; frame < 4; ++frame)
	{
		meter.beginFrame();
		{
			auto tilePreparation = meter.measure();
			spend(12ms);
		}
		{
			auto paint = meter.measure();
			spend(1ms);
		}
		quality.update(RenderingQuality::Mode::Auto, {}, {meter.work(), 10ms, now}, now);
		now += 10ms;
	}
	EXPECT_TRUE(quality.constrained());
}

TEST_F(RenderWorkMeterTest, ExpensiveExcludedWorkAloneDoesNotLowerQuality)
{
	RenderingQuality quality({100ms, 30ms, 3, 60ms, 200ms, 40ms});
	auto now = RenderingQuality::Clock::time_point{} + 1s;
	for(int frame = 0; frame < 30; ++frame)
	{
		meter.beginFrame();
		spend(200ms);
		{
			auto paint = meter.measure();
			spend(2ms);
		}
		spend(100ms);
		quality.update(RenderingQuality::Mode::Auto, {}, {meter.work(), 10ms, now}, now);
		now += 10ms;
	}
	EXPECT_FALSE(quality.constrained());
}

TEST_F(RenderWorkMeterTest, ExpensiveTimerPreparationCannotCreateFalseHealthyRecoveryConfidence)
{
	RenderingQuality quality({100ms, 30ms, 3, 60ms, 200ms, 40ms});
	auto now = RenderingQuality::Clock::time_point{} + 1s;
	const RenderingQuality::MemoryInput warning{RenderingQuality::MemoryCondition::Unknown, now, 1};
	for(int frame = 0; frame < 40; ++frame)
	{
		meter.beginFrame();
		{
			auto tilePreparation = meter.measure();
			spend(12ms);
		}
		{
			auto paint = meter.measure();
			spend(1ms);
		}
		quality.update(RenderingQuality::Mode::Auto, warning, {meter.work(), 10ms, now}, now);
		now += 10ms;
	}
	EXPECT_TRUE(quality.constrained());
}
