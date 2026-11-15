/*
 * MemoryBudgetedCacheTest.cpp, part of VCMI engine
 */
#include "StdInc.h"

#include "client/render/MemoryBudgetedCache.h"
#include "lib/memory/MemoryBudget.h"

#include <gtest/gtest.h>

namespace
{
class TestAsset final : public ICacheableAsset
{
public:
	explicit TestAsset(size_t bytes) : size(bytes) {}
	size_t bytesUsed() const override { return size; }

private:
	size_t size;
};

class TestAssetPin final
{
public:
	TestAssetPin(std::shared_ptr<TestAsset> asset, std::weak_ptr<MemoryReclaimer> reclaimer)
		:asset(std::move(asset)), reclaimer(std::move(reclaimer)) {}

	~TestAssetPin()
	{
		asset.reset();
		if(auto owner = reclaimer.lock())
			owner->notifyReclaimableChange();
	}

private:
	std::shared_ptr<TestAsset> asset;
	std::weak_ptr<MemoryReclaimer> reclaimer;
};

class ThrowingSizeAsset final : public ICacheableAsset
{
public:
	explicit ThrowingSizeAsset(size_t bytes) : bytes(bytes) {}
	size_t bytes;
	bool fail = false;
	size_t bytesUsed() const override
	{
		if(fail)
			throw std::runtime_error("Injected measurement failure");
		return bytes;
	}
};
}

TEST(MemoryBudgetedCacheTest, ReclaimDropsOnlyUnpinnedAssets)
{
	MemoryBudgetedCache cache;
	cache.setBudget(1024);

	auto idle = std::make_shared<TestAsset>(100);
	std::weak_ptr<TestAsset> idleWeak = idle;
	cache.store(AnimationPath::builtin("idle.def"), idle);
	idle.reset();

	auto pinned = std::make_shared<TestAsset>(200);
	std::weak_ptr<TestAsset> pinnedWeak = pinned;
	cache.store(AnimationPath::builtin("pinned.def"), pinned);

	EXPECT_EQ(cache.reclaimIdle(), 100u);
	EXPECT_TRUE(idleWeak.expired());
	EXPECT_FALSE(pinnedWeak.expired());
	EXPECT_EQ(cache.reclaimIdle(), 0u);
}

TEST(MemoryBudgetedCacheTest, PinReleaseRetriesAnEmptyScanInTheSameWarningEpoch)
{
	auto cache = std::make_shared<MemoryBudgetedCache>();
	cache->setBudget(1024);
	auto asset = std::make_shared<TestAsset>(200);
	cache->store(AnimationPath::builtin("pinned.def"), asset);

	std::weak_ptr<MemoryBudgetedCache> weakCache = cache;
	auto reclaimer = std::make_shared<MemoryReclaimer>([weakCache](uint64_t requestedBytes) -> uint64_t
	{
		if(auto retained = weakCache.lock())
			return retained->reclaimIdle(requestedBytes);
		return 0;
	});
	auto pin = std::make_unique<TestAssetPin>(asset, reclaimer);
	asset.reset();

	MemoryBudget budget;
	budget.notifyPressureWarning();
	EXPECT_EQ(budget.reclaim(*reclaimer), 0u);
	EXPECT_EQ(budget.reclaim(*reclaimer), 0u);

	pin.reset();

	EXPECT_EQ(budget.reclaim(*reclaimer), 200u);
}

TEST(MemoryBudgetedCacheTest, FailedRefreshKeepsCoherentAccountingForSubsequentEvictionAndReclaim)
{
	MemoryBudgetedCache cache;
	cache.setBudget(1024);
	auto first = std::make_shared<ThrowingSizeAsset>(100);
	auto second = std::make_shared<ThrowingSizeAsset>(200);
	std::weak_ptr<ThrowingSizeAsset> firstWeak = first;
	cache.store(AnimationPath::builtin("first"), first);
	cache.store(AnimationPath::builtin("second"), second);
	second->bytes = 300;
	first->fail = true; // The more recently used second asset is measured first.
	EXPECT_THROW(cache.refresh(), std::runtime_error);
	first->fail = false;
	first.reset();
	second.reset();
	auto third = std::make_shared<TestAsset>(50);
	cache.store(AnimationPath::builtin("third"), third);
	third.reset();
	cache.setBudget(400);
	cache.takeEvicted().clear();
	EXPECT_TRUE(firstWeak.expired());
	EXPECT_EQ(cache.reclaimIdle(), 350u);
}
