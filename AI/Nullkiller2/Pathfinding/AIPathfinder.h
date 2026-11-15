/*
* AIPathfinder.h, part of VCMI engine
*
* Authors: listed in file AUTHORS in main folder
*
* License: GNU General Public License v2.0 or later
* Full text of license available in license.txt file, in main folder
*
*/

#pragma once

#include "AINodeStorage.h"
#include "ObjectGraph.h"
#include "GraphPaths.h"
#include "../AIUtility.h"

namespace NK2AI
{

class Nullkiller;

class DLL_LINKAGE PathfindingAllocationFailure : public std::bad_alloc
{
public:
	const char * what() const noexcept override { return "AI pathfinding workspace allocation failed"; }
};

struct PathfinderSettings
{
	static constexpr uint8_t MaxTurnDistanceLimit = 255;

	bool useHeroChain;
	uint8_t scoutTurnDistanceLimit;
	uint8_t mainTurnDistanceLimit;
	bool allowBypassObjects;
	bool useDimensionDoor;

	PathfinderSettings()
		:useHeroChain(false),
		scoutTurnDistanceLimit(MaxTurnDistanceLimit),
		mainTurnDistanceLimit(MaxTurnDistanceLimit),
		allowBypassObjects(true),
		useDimensionDoor(true)
	{ }
};

class AIPathfinder
{
private:
	std::shared_ptr<AINodeStorage> storage;
	Nullkiller * aiNk;
	MemoryBudget & memoryBudget;
	std::map<ObjectInstanceID, std::unique_ptr<GraphPaths>> heroGraphs;

public:
	explicit AIPathfinder(Nullkiller * aiNk, MemoryBudget & budget = MemoryBudget::instance());
	/// Caller invalidates prior paths and joins workers before releasing their storage.
	void releaseWorkspace();
	void calculatePathInfo(std::vector<AIPath> & paths, const int3 & tile, bool includeGraph = false) const;
	void calculatePathSummaries(std::vector<AIPathSummary> & summaries, const int3 & tile) const;
	bool calculatePathInfo(AIPath & path, const AIPathSummary & summary) const;
	bool isTileAccessible(const HeroPtr & hero, const int3 & tile) const;
	void updatePaths(const HeroMap<HeroRole> & heroes, PathfinderSettings pathfinderSettings);
	void updateGraphs(const HeroMap<HeroRole> & heroes, uint8_t mainScanDepth, uint8_t scoutScanDepth);
	void calculateQuickPathsWithBlocker(std::vector<AIPath> & result, const std::vector<const CGHeroInstance *> & heroes, const int3 & tile);

	std::shared_ptr<AINodeStorage>getStorage()
	{
		return storage;
	}

	std::vector<AIPath> getPathInfo(const int3 & tile, const bool includeGraph = false) const
	{
		std::vector<AIPath> result;
		calculatePathInfo(result, tile, includeGraph);
		return result;
	}
};

}
