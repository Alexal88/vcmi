/*
 * RenderingQualityTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "client/render/RenderingQuality.h"

namespace
{
using Quality = RenderingQuality;
using namespace std::chrono_literals;

class RenderingQualityTest : public testing::Test
{
protected:
	Quality::Policy policy{100ms, 30ms, 3, 60ms, 200ms, 40ms};
	Quality quality{policy};
	Quality::Clock::time_point now = Quality::Clock::time_point{} + 1s;
	Quality::MemoryInput memory;
	Quality::RenderWorkInput render;

	void frame(std::chrono::nanoseconds work = 5ms, Quality::Mode mode = Quality::Mode::Auto)
	{
		render = {work, 10ms, now};
		quality.update(mode, memory, render, now);
		now += 10ms;
	}

	void healthyFrames(int count)
	{
		for(int i = 0; i < count; ++i)
			frame();
	}
};
}

TEST_F(RenderingQualityTest, AutoStartsAtFullQualityWithUnknownMemoryAndHealthyRenderWork)
{
	healthyFrames(30);
	EXPECT_FALSE(quality.constrained());
	EXPECT_EQ(quality.state(), Quality::State::Normal);
	EXPECT_EQ(quality.epoch(), 0);
}

TEST_F(RenderingQualityTest, FreshMemoryPressureTriggersIndependentlyOfHealthyRenderWork)
{
	memory = {Quality::MemoryCondition::Pressure, now, 0};
	frame();
	EXPECT_TRUE(quality.constrained());
	EXPECT_EQ(quality.reason(), Quality::Reason::Memory);
}

TEST_F(RenderingQualityTest, SustainedRenderOverrunTriggersIndependentlyOfUnknownMemory)
{
	for(int i = 0; i < 4; ++i)
		frame(12ms);
	EXPECT_TRUE(quality.constrained());
	EXPECT_EQ(quality.reason(), Quality::Reason::Render);
}

TEST_F(RenderingQualityTest, SlidingWindowDetectsPersistentEightOfTenOverrunsDespiteJitter)
{
	policy.overloadDuration = 90ms;
	policy.minimumOverloadSamples = 8;
	quality = Quality(policy);
	for(int i = 0; i < 30; ++i)
		frame(i % 5 < 4 ? 14ms : 9ms);
	EXPECT_TRUE(quality.constrained());
}

TEST_F(RenderingQualityTest, IsolatedSlowFrameDoesNotReduceQuality)
{
	frame(80ms);
	healthyFrames(30);
	EXPECT_FALSE(quality.constrained());
}

TEST_F(RenderingQualityTest, UnknownStaleAndRepeatedRenderSamplesDoNotAccumulateOverload)
{
	render = {100ms, 10ms, now};
	quality.update(Quality::Mode::Auto, memory, render, now);
	for(int i = 0; i < 30; ++i)
	{
		now += 10ms;
		quality.update(Quality::Mode::Auto, memory, render, now);
	}
	EXPECT_FALSE(quality.constrained());
	render = {std::nullopt, 10ms, now};
	quality.update(Quality::Mode::Auto, memory, render, now);
	EXPECT_FALSE(quality.constrained());
}

TEST_F(RenderingQualityTest, StaleOrFutureMemoryPressureCannotTriggerQualityReduction)
{
	memory = {Quality::MemoryCondition::Pressure, now - 1s, 0};
	frame();
	EXPECT_FALSE(quality.constrained());
	memory = {Quality::MemoryCondition::Pressure, now + 1s, 0};
	frame();
	EXPECT_FALSE(quality.constrained());
}

TEST_F(RenderingQualityTest, OutOfOrderMemorySamplesCannotTriggerOrClearPressure)
{
	memory = {Quality::MemoryCondition::Normal, now, 0};
	frame();
	memory = {Quality::MemoryCondition::Pressure, now - 20ms, 0};
	frame();
	EXPECT_FALSE(quality.constrained());
	memory = {Quality::MemoryCondition::Pressure, now, 0};
	frame();
	ASSERT_TRUE(quality.constrained());
	memory = {Quality::MemoryCondition::Normal, now - 20ms, 0};
	healthyFrames(20);
	EXPECT_TRUE(quality.constrained());
}

TEST_F(RenderingQualityTest, FullModeKeepsQualityDespiteBothPressureInputs)
{
	memory = {Quality::MemoryCondition::Pressure, now, 1};
	for(int i = 0; i < 40; ++i)
		frame(20ms, Quality::Mode::Full);
	EXPECT_FALSE(quality.constrained());
	EXPECT_EQ(quality.state(), Quality::State::Normal);
}

TEST_F(RenderingQualityTest, ReturningFromFullToAutoHonorsAnUnresolvedFreshWarning)
{
	memory = {Quality::MemoryCondition::Unknown, now, 1};
	frame(5ms, Quality::Mode::Full);
	EXPECT_FALSE(quality.constrained());
	frame();
	EXPECT_TRUE(quality.constrained());
}

TEST_F(RenderingQualityTest, EconomyReducesProactivelyWithoutPressure)
{
	frame(5ms, Quality::Mode::Economy);
	EXPECT_TRUE(quality.constrained());
	EXPECT_EQ(quality.reason(), Quality::Reason::Manual);
	frame(5ms, Quality::Mode::Full);
	EXPECT_FALSE(quality.constrained());
}

TEST_F(RenderingQualityTest, MeasuredMemoryPressureNeedsFreshNormalEvidenceBeforeRecovery)
{
	memory = {Quality::MemoryCondition::Pressure, now, 0};
	frame();
	memory = {};
	healthyFrames(40);
	EXPECT_TRUE(quality.constrained());
	memory = {Quality::MemoryCondition::Normal, now, 0};
	healthyFrames(8);
	EXPECT_EQ(quality.state(), Quality::State::Recovering);
	EXPECT_FALSE(quality.constrained());
	healthyFrames(5);
	EXPECT_EQ(quality.state(), Quality::State::Normal);
}

TEST_F(RenderingQualityTest, WarningWithUnknownHeadroomAllowsOnlyQuietAndCpuStableBestEffortRecovery)
{
	memory = {Quality::MemoryCondition::Unknown, now, 1};
	frame();
	EXPECT_TRUE(quality.constrained());
	healthyFrames(15);
	EXPECT_TRUE(quality.constrained());
	healthyFrames(8);
	EXPECT_EQ(quality.state(), Quality::State::Recovering);
	EXPECT_FALSE(quality.constrained());
}

TEST_F(RenderingQualityTest, UnknownRenderWorkCannotProveWarningRecovery)
{
	memory = {Quality::MemoryCondition::Unknown, now, 1};
	frame();
	for(int i = 0; i < 50; ++i)
	{
		now += 10ms;
		render = {std::nullopt, 10ms, now};
		quality.update(Quality::Mode::Auto, memory, render, now);
	}
	EXPECT_TRUE(quality.constrained());
}

TEST_F(RenderingQualityTest, NewWarningOrRenderPressureDuringRecoveryReturnsToConstrained)
{
	for(int i = 0; i < 4; ++i)
		frame(12ms);
	healthyFrames(8);
	ASSERT_EQ(quality.state(), Quality::State::Recovering);
	const auto previous = quality.epoch();
	memory = {Quality::MemoryCondition::Unknown, now, 1};
	frame();
	EXPECT_TRUE(quality.constrained());
	EXPECT_GT(quality.epoch(), previous);
}

TEST_F(RenderingQualityTest, LongWallClockWaitWithoutCpuRenderWorkDoesNotTrigger)
{
	for(int i = 0; i < 10; ++i)
	{
		now += 5s; // AI, autosave, disk IO, vsync and pacing have no render CPU sample here.
		frame(2ms);
	}
	EXPECT_FALSE(quality.constrained());
}

TEST_F(RenderingQualityTest, InvalidBudgetsNegativeWorkAndFutureWorkAreUnknown)
{
	for(int i = 0; i < 30; ++i)
	{
		render = {20ms, 0ms, now};
		quality.update(Quality::Mode::Auto, memory, render, now);
		render = {-20ms, 10ms, now};
		quality.update(Quality::Mode::Auto, memory, render, now);
		render = {20ms, 10ms, now + 1s};
		quality.update(Quality::Mode::Auto, memory, render, now);
		now += 10ms;
	}
	EXPECT_FALSE(quality.constrained());
}

TEST_F(RenderingQualityTest, SustainedRenderPressureDuringRecoveryReturnsToConstrained)
{
	for(int i = 0; i < 4; ++i)
		frame(12ms);
	healthyFrames(8);
	ASSERT_EQ(quality.state(), Quality::State::Recovering);
	for(int i = 0; i < 4; ++i)
		frame(12ms);
	EXPECT_TRUE(quality.constrained());
}

TEST_F(RenderingQualityTest, StaleHealthyWorkCannotCompleteRecovery)
{
	memory = {Quality::MemoryCondition::Unknown, now, 1};
	frame();
	healthyFrames(3);
	now += 1s;
	quality.update(Quality::Mode::Auto, memory, render, now);
	EXPECT_TRUE(quality.constrained());
}

TEST_F(RenderingQualityTest, ThreadCpuClockIsMonotonicWhenSupported)
{
	const auto before = Quality::threadCpuTime();
	const auto after = Quality::threadCpuTime();
	if(before && after)
	{
		EXPECT_GE(*after, *before);
	}
}

TEST_F(RenderingQualityTest, ParsesOnlyThreeDocumentedModes)
{
	EXPECT_EQ(Quality::parseMode("auto"), Quality::Mode::Auto);
	EXPECT_EQ(Quality::parseMode("full"), Quality::Mode::Full);
	EXPECT_EQ(Quality::parseMode("economy"), Quality::Mode::Economy);
	EXPECT_EQ(Quality::parseMode("invalid"), Quality::Mode::Auto);
}
