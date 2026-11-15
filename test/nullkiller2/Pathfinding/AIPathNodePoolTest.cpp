/*
 * AIPathNodePoolTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"

#include "AI/Nullkiller2/Pathfinding/AINodeStorage.h"

namespace
{

using NK2AI::AIPathNodePool;

TEST(Nullkiller2_Pathfinding_AIPathNodePool, allocatesOnlyOccupiedTiles)
{
	AIPathNodePool pool(int3(4, 4, 1), 2);
	EXPECT_FALSE(pool.beginGeneration());

	const int3 occupied(2, 1, 0);
	auto * first = pool.allocate(occupied);

	ASSERT_NE(first, nullptr);
	EXPECT_EQ(first->coord, occupied);
	EXPECT_EQ(pool.get(occupied), std::vector<NK2AI::AIPathNode *>({ first }));
	EXPECT_TRUE(pool.get(int3(0, 0, 0)).empty());
}

TEST(Nullkiller2_Pathfinding_AIPathNodePool, preservesLogicalSlotOrder)
{
	AIPathNodePool pool(int3(4, 4, 1), 2);
	pool.beginGeneration();

	const int3 tile(2, 1, 0);
	const auto firstOrder = pool.nextStorageOrder(tile);
	auto * first = pool.allocate(tile);
	const auto secondOrder = pool.nextStorageOrder(tile);
	auto * second = pool.allocate(tile);

	ASSERT_NE(first, nullptr);
	ASSERT_NE(second, nullptr);
	EXPECT_EQ(first->storageOrder, firstOrder);
	EXPECT_EQ(second->storageOrder, secondOrder);
	EXPECT_EQ(first->storageOrder + 1, second->storageOrder);
	EXPECT_EQ(pool.get(tile), std::vector<NK2AI::AIPathNode *>({ first, second }));
	EXPECT_EQ(pool.allocate(tile), nullptr);
}

TEST(Nullkiller2_Pathfinding_AIPathNodePool, ordersPendingSlotsAfterAllocatedNodes)
{
	AIPathNodePool pool(int3(4, 4, 1), 4);
	pool.beginGeneration();

	const int3 tile(2, 1, 0);
	auto * allocated = pool.allocate(tile);

	ASSERT_NE(allocated, nullptr);
	EXPECT_EQ(pool.nextStorageOrder(tile), allocated->storageOrder + 1);
	EXPECT_EQ(pool.nextStorageOrder(tile, 1), allocated->storageOrder + 2);
}

TEST(Nullkiller2_Pathfinding_AIPathNodePool, keepsPointersStable)
{
	AIPathNodePool pool(int3(64, 1, 1), 1);
	pool.beginGeneration();

	auto * first = pool.allocate(int3(0, 0, 0));
	ASSERT_NE(first, nullptr);

	for(int x = 1; x < 64; ++x)
		ASSERT_NE(pool.allocate(int3(x, 0, 0)), nullptr);

	EXPECT_EQ(first->coord, int3(0, 0, 0));
	EXPECT_EQ(pool.get(int3(0, 0, 0)).front(), first);
}

TEST(Nullkiller2_Pathfinding_AIPathNodePool, resetsTilesByGeneration)
{
	AIPathNodePool pool(int3(2, 2, 1), 2);
	pool.beginGeneration();
	ASSERT_NE(pool.allocate(int3(1, 1, 0)), nullptr);

	EXPECT_FALSE(pool.beginGeneration());
	EXPECT_TRUE(pool.get(int3(1, 1, 0)).empty());

	auto * current = pool.allocate(int3(1, 1, 0));
	ASSERT_NE(current, nullptr);
	EXPECT_EQ(pool.get(int3(1, 1, 0)).front(), current);
}

TEST(Nullkiller2_Pathfinding_AIPathNodePool, releasesLargeMapCapacityOnlyAtNewGeneration)
{
	AIPathNodePool pool(int3(252, 252, 2), 4);
	pool.beginGeneration();
	auto * first = pool.allocate(int3(0, 0, 0));
	ASSERT_NE(first, nullptr);
	for(int z = 0; z < 2; ++z)
		for(int x = 1; x < 64; ++x)
			for(int y = 0; y < 64; ++y)
				ASSERT_NE(pool.allocate(int3(x, y, z)), nullptr);
	EXPECT_EQ(first->coord, int3(0, 0, 0));
	EXPECT_GT(pool.retainedBytes(), 0);
	const auto previousGeneration = pool.getGeneration();
	pool.beginGeneration(true);
	EXPECT_GT(pool.getGeneration(), previousGeneration);
	EXPECT_EQ(pool.retainedBytes(), 0);
	EXPECT_TRUE(pool.get(int3(0, 0, 0)).empty());

	const auto order = pool.nextStorageOrder(int3(63, 63, 1));
	auto * current = pool.allocate(int3(63, 63, 1));
	ASSERT_NE(current, nullptr);
	EXPECT_EQ(current->storageOrder, order);
}

TEST(Nullkiller2_Pathfinding_AIPathNodePool, preservesOrdersAcrossReuseAndReclamation)
{
	AIPathNodePool pool(int3(10, 10, 2), 4);
	std::vector<uint64_t> expected;
	for(bool release : {false, false, true, false, true})
	{
		pool.beginGeneration(release);
		std::vector<uint64_t> actual;
		for(int z = 0; z < 2; ++z)
			for(int slot = 0; slot < 4; ++slot)
			{
				auto * node = pool.allocate(int3(5, 5, z));
				ASSERT_NE(node, nullptr);
				node->layer = z == 0 ? EPathfindingLayer::LAND : EPathfindingLayer::SAIL;
				actual.push_back(node->storageOrder);
			}
		if(expected.empty())
			expected = actual;
		EXPECT_EQ(actual, expected);
	}
}

TEST(Nullkiller2_Pathfinding_AIPathNodePool, deniesKnownGrowthAndAllowsUnknownWithoutLeakingReservations)
{
	auto now = std::chrono::steady_clock::now();
	std::optional<uint64_t> headroom = 1024 * 1024;
	MemoryBudget budget([&] { return ProcessMemorySample{{}, {headroom, headroom ? MemorySource::Injected : MemorySource::Unknown}, now}; },
		[&] { return now; }, std::chrono::seconds(1));
	AIPathNodePool pool(int3(2, 2, 1), 2, budget);
	pool.beginGeneration();
	headroom = 0;
	EXPECT_THROW(pool.allocate(int3(0, 0, 0)), std::bad_alloc);
	EXPECT_EQ(budget.observe().pendingBytes, 0);
	pool.beginGeneration(true);
	headroom.reset();
	EXPECT_NE(pool.allocate(int3(0, 0, 0)), nullptr);
	EXPECT_EQ(budget.observe().pendingBytes, 0);
}

TEST(Nullkiller2_Pathfinding_AIPathNodePool, warningReclaimsOnlyWhenTheOwnerBeginsANewGeneration)
{
	auto now = std::chrono::steady_clock::now();
	MemoryBudget budget([&] { return ProcessMemorySample{{}, {}, now}; }, [&] { return now; }, std::chrono::seconds(1));
	AIPathNodePool pool(int3(2, 2, 1), 2, budget);
	pool.beginGeneration();
	auto * active = pool.allocate(int3(0, 0, 0));
	ASSERT_NE(active, nullptr);
	budget.notifyPressureWarning();
	EXPECT_EQ(pool.get(int3(0, 0, 0)).front(), active);
	EXPECT_GT(pool.retainedBytes(), 0);
	pool.beginGeneration();
	EXPECT_EQ(pool.retainedBytes(), 0);
	EXPECT_TRUE(pool.get(int3(0, 0, 0)).empty());
	budget.acknowledgePressureWarning(budget.observe().warningEpoch);
	ASSERT_NE(pool.allocate(int3(0, 0, 0)), nullptr);
	const auto retained = pool.retainedBytes();
	pool.beginGeneration();
	EXPECT_EQ(pool.retainedBytes(), retained);
}

TEST(Nullkiller2_Pathfinding_AIPathNodePool, deniedSegmentGrowthDoesNotFreeActiveNodes)
{
	auto now = std::chrono::steady_clock::now();
	uint64_t headroom = 1024 * 1024;
	MemoryBudget budget([&] { return ProcessMemorySample{{}, {headroom, MemorySource::Injected}, now}; }, [&] { return now; }, std::chrono::seconds(1));
	AIPathNodePool pool(int3(2, 1, 1), 4, budget);
	for(int x = 0; x < 2; ++x)
	{
		pool.beginGeneration();
		for(int slot = 0; slot < 4; ++slot)
			ASSERT_NE(pool.allocate(int3(x, 0, 0)), nullptr);
	}
	pool.beginGeneration();
	for(int slot = 0; slot < 4; ++slot)
		ASSERT_NE(pool.allocate(int3(0, 0, 0)), nullptr);
	const auto * active = pool.get(int3(0, 0, 0)).front();
	headroom = 0;
	EXPECT_THROW(pool.allocate(int3(1, 0, 0)), std::bad_alloc);
	EXPECT_EQ(active->coord, int3(0, 0, 0));
	EXPECT_EQ(budget.observe().pendingBytes, 0);
	pool.beginGeneration(true);
	EXPECT_EQ(pool.retainedBytes(), 0);
}

TEST(Nullkiller2_Pathfinding_AIPathNodePool, failedGenerationRejectsFurtherGrowthUntilOwnerReset)
{
	auto now = std::chrono::steady_clock::now();
	uint64_t headroom = 1024 * 1024;
	MemoryBudget budget([&] { return ProcessMemorySample{{}, {headroom, MemorySource::Injected}, now}; }, [&] { return now; }, std::chrono::seconds(1));
	AIPathNodePool pool(int3(1, 1, 1), 2, budget);
	pool.beginGeneration();
	headroom = 0;
	EXPECT_THROW(pool.allocate(int3(0, 0, 0)), std::bad_alloc);
	headroom = 1024 * 1024;
	EXPECT_THROW(pool.allocate(int3(0, 0, 0)), std::bad_alloc);
	pool.beginGeneration();
	EXPECT_EQ(pool.retainedBytes(), 0);
	EXPECT_NE(pool.allocate(int3(0, 0, 0)), nullptr);
}

TEST(Nullkiller2_Pathfinding_AIPathNodePool, pointerPreallocationFallsBackToRequiredSlotUnderPressure)
{
	auto now = std::chrono::steady_clock::now();
	uint64_t headroom = 1024 * 1024;
	MemoryBudget budget([&] { return ProcessMemorySample{{}, {headroom, MemorySource::Injected}, now}; }, [&] { return now; }, std::chrono::seconds(1));
	AIPathNodePool pool(int3(3, 1, 1), 16, budget);
	pool.beginGeneration();
	for(int slot = 0; slot < 16; ++slot)
		ASSERT_NE(pool.allocate(int3(0, 0, 0)), nullptr);
	pool.beginGeneration();
	for(int slot = 0; slot < 4; ++slot)
		ASSERT_NE(pool.allocate(int3(1, 0, 0)), nullptr);
	headroom = sizeof(NK2AI::AIPathNode *);
	EXPECT_NE(pool.allocate(int3(2, 0, 0)), nullptr);
	EXPECT_EQ(budget.observe().pendingBytes, 0);
}

TEST(Nullkiller2_Pathfinding_AIPathNodePool, acknowledgedWarningStillReclaimsOnceAtThePoolBoundary)
{
	auto now = std::chrono::steady_clock::now();
	MemoryBudget budget([&] { return ProcessMemorySample{{}, {}, now}; }, [&] { return now; }, std::chrono::seconds(1));
	AIPathNodePool pool(int3(2, 2, 1), 2, budget);
	pool.beginGeneration();
	ASSERT_NE(pool.allocate(int3(0, 0, 0)), nullptr);
	budget.notifyPressureWarning();
	budget.acknowledgePressureWarning(budget.observe().warningEpoch);
	EXPECT_FALSE(budget.observe().pressureWarning);
	pool.beginGeneration();
	EXPECT_EQ(pool.retainedBytes(), 0);
	ASSERT_NE(pool.allocate(int3(0, 0, 0)), nullptr);
	const auto retained = pool.retainedBytes();
	pool.beginGeneration();
	EXPECT_EQ(pool.retainedBytes(), retained);
}

}
