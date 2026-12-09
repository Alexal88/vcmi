/*
 * MemoryBudgetTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"

#include "lib/memory/MemoryBudget.h"
#include "client/LowMemoryRecoveryPolicy.h"

namespace
{
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

TEST(LowMemoryRecoveryPolicyTest, RequiresSustainedLowHeadroomAfterReclamation)
{
	constexpr uint64_t mib = 1024 * 1024;
	LowMemoryRecoveryPolicy policy;
	const Clock::time_point start{1s};
	EXPECT_FALSE(policy.needsRecovery(31 * mib, start));
	EXPECT_FALSE(policy.needsRecovery(31 * mib, start + 250ms));
	EXPECT_FALSE(policy.needsRecovery(31 * mib, start + 500ms));
	EXPECT_FALSE(policy.needsRecovery(31 * mib, start + 750ms));
	EXPECT_TRUE(policy.needsRecovery(31 * mib, start + 1s));
}

TEST(LowMemoryRecoveryPolicyTest, ImmediateCriticalRecoveryIsLatchedUntilMemoryReturns)
{
	constexpr uint64_t mib = 1024 * 1024;
	LowMemoryRecoveryPolicy policy;
	const Clock::time_point start{1s};
	EXPECT_TRUE(policy.needsRecovery(10 * mib, start));
	policy.recoveryStarted();
	EXPECT_FALSE(policy.needsRecovery(10 * mib, start + 250ms));
	EXPECT_FALSE(policy.needsRecovery(45 * mib, start + 500ms));
	EXPECT_FALSE(policy.needsRecovery(10 * mib, start + 750ms));
	EXPECT_FALSE(policy.needsRecovery(64 * mib, start + 1s));
	EXPECT_TRUE(policy.needsRecovery(10 * mib, start + 1250ms));
}

class MemoryBudgetTest : public ::testing::Test
{
protected:
	Clock::time_point now{1s};
	ProcessMemorySample sample{{400, MemorySource::Injected}, {100, MemorySource::Injected}, now};
	MemoryBudget budget{[this] { return sample; }, [this] { return now; }, 1s, 10};
};

TEST_F(MemoryBudgetTest, reservationsReleaseAndMoveTheirCharge)
{
	{
		auto first = budget.tryReserve(50);
		auto second = budget.tryReserve(40);
		EXPECT_EQ(budget.tryReserve(1).admission(), MemoryAdmission::Denied);
		first = std::move(second);
		EXPECT_EQ(budget.observe().pendingBytes, 40);
		EXPECT_EQ(second.admission(), MemoryAdmission::Denied);
		auto moved = std::move(first);
		EXPECT_EQ(budget.observe().pendingBytes, 40);
	}
	EXPECT_EQ(budget.observe().pendingBytes, 0);
	EXPECT_EQ(budget.tryReserve(90).admission(), MemoryAdmission::Granted);
}

TEST_F(MemoryBudgetTest, calibrationDerivesHeadroomAndPreservesOneEighthReserve)
{
	sample.headroom = {};
	budget.configureCalibratedLimit(800);
	const auto observation = budget.observe();
	EXPECT_EQ(observation.sample.headroom.bytes, 400);
	EXPECT_EQ(observation.sample.headroom.source, MemorySource::DeviceCalibration);
	EXPECT_EQ(observation.calibratedLimitBytes, 800);
	EXPECT_EQ(observation.reserveBytes, 100);
	auto ticket = budget.tryReserve(300);
	EXPECT_EQ(ticket.admission(), MemoryAdmission::Granted);
	EXPECT_EQ(budget.tryReserve(1).admission(), MemoryAdmission::Denied);
	EXPECT_EQ(budget.observe().pendingBytes, 300);
}

TEST_F(MemoryBudgetTest, calibratedMissingStaleAndFutureSamplesDenyWithoutCharging)
{
	budget.configureCalibratedLimit(800);
	sample.headroom = {};
	now += 2s;
	EXPECT_EQ(budget.observe().state, MemorySampleState::Stale);
	EXPECT_EQ(budget.tryReserve(1).admission(), MemoryAdmission::Denied);
	sample.sampledAt = now + 1s;
	EXPECT_EQ(budget.observe().state, MemorySampleState::Unknown);
	EXPECT_EQ(budget.tryReserve(1).admission(), MemoryAdmission::Denied);
	sample = {};
	EXPECT_EQ(budget.observe().state, MemorySampleState::Unknown);
	EXPECT_FALSE(budget.observe().sample.headroom.bytes);
	EXPECT_EQ(budget.tryReserve(1).admission(), MemoryAdmission::Denied);
	EXPECT_EQ(budget.observe().pendingBytes, 0);
}

TEST_F(MemoryBudgetTest, LowYieldBackoffAllowsEmergencyReclamation)
{
	MemoryReclaimer renderer([](uint64_t) { return 1; }, 100ms, 500ms);
	EXPECT_EQ(budget.reclaim(renderer, 200, false), 1);
	now += 100ms;
	EXPECT_EQ(budget.reclaim(renderer, 200, false), 0);
	EXPECT_EQ(budget.tryReserve(200).admission(), MemoryAdmission::Denied);
	now += 400ms;
	EXPECT_EQ(budget.reclaim(renderer, 200, false), 1);
	EXPECT_EQ(budget.reclaim(renderer, 200, true), 1);
	budget.notifyPressureWarning(true);
	EXPECT_EQ(budget.reclaim(renderer), 1);
}
}
