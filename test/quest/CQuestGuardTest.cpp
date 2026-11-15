/*
 * CQuestGuardTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"

#include "QuestScenarios.h"
#include "QuestTest.h"

#include "../../lib/CPlayerState.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CGObjectInstance.h"
#include "../../lib/mapObjects/Quest.h"

// Quest guard behaviour as seen from the adventure map: blocking pathfinding,
// accepting payment, and getting torn down.

using namespace QuestScenarios;

class QuestGuardTest : public QuestTest {};

TEST_F(QuestGuardTest, RemovalWaitsForVisitCompletion)
{
	auto scenario = questGuard();
	ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(scenario.builder)));
	const auto * guard = findObjectAt(scenario.questPos);
	ASSERT_NE(guard, nullptr);
	const auto id = guard->id;

	gameEvents().removeAfterVisit(id);
	gameEvents().removeAfterVisit(id); // The server's removal flag is idempotent.
	EXPECT_EQ(findObjectAt(scenario.questPos), guard)
		<< "removeAfterVisit must keep the object alive for reward continuations";
	gameEvents().completeVisit();
	EXPECT_EQ(findObjectAt(scenario.questPos), nullptr);
	gameEvents().completeVisit();
}

TEST_F(QuestGuardTest, PendingDialogKeepsScheduledRemovalDeferred)
{
	auto scenario = questGuard();
	ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(scenario.builder)));
	const auto * guard = findObjectAt(scenario.questPos);
	ASSERT_NE(guard, nullptr);
	gameEvents().blockingDialogs.emplace_back();
	gameEvents().removeAfterVisit(guard->id);
	gameEvents().completeVisit();
	EXPECT_EQ(findObjectAt(scenario.questPos), guard);

	gameEvents().blockingDialogs.clear();
	gameEvents().experienceGranted = true;
	gameEvents().completeVisit();
	EXPECT_EQ(findObjectAt(scenario.questPos), guard);
	gameEvents().experienceGranted = false;
	gameEvents().completeVisit();
	EXPECT_EQ(findObjectAt(scenario.questPos), nullptr);
}

TEST_F(QuestGuardTest, PassableForColor_alwaysFalse)
{
	// A fresh quest guard blocks every colour — no hero can walk through it
	// before the quest is completed.
	auto s = questGuard();
	ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(s.builder)));

	const auto * guard = findObjectAt(s.questPos);
	ASSERT_NE(guard, nullptr);
	for(int c = 0; c < PlayerColor::PLAYER_LIMIT_I; ++c)
		EXPECT_FALSE(guard->passableFor(PlayerColor(c)))
			<< "quest guard should block colour " << c << " before completion";
}

TEST_F(QuestGuardTest, BlockVisitIsTrue_cannotBeTriggeredFromOnTop)
{
	// A hero stepping on the guard tile gets the quest dialog instead of
	// silently triggering it; this asserts the underlying "blocked visitable"
	// flag the pathfinder consults.
	auto s = questGuard();
	ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(s.builder)));

	const auto * guard = findObjectAt(s.questPos);
	ASSERT_NE(guard, nullptr);
	EXPECT_TRUE(guard->isBlockedVisitable());
}

TEST_F(QuestGuardTest, SatisfiedQuest_takesResourcesAndRemovesObjectOnAcceptance)
{
	// Paying a "bring 1000 wood" guard deducts exactly 1000 wood, and the guard
	// then disappears from the map so the hero can pass through.
	auto s = questGuard();
	ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(s.builder)));

	grantResources(PlayerColor(0), GameResID(GameResID::WOOD), 1500);
	const auto woodBefore = gameState()->players.at(PlayerColor(0)).resources[GameResID::WOOD];
	ASSERT_GE(woodBefore, 1000) << "scenario must leave hero with at least the demanded amount";

	auto * hero  = findHeroAt(s.heroPos);
	auto * guard = findObjectAt(s.questPos);
	ASSERT_NE(hero,  nullptr);
	ASSERT_NE(guard, nullptr);

	visit(hero, guard);
	ASSERT_EQ(gameEvents().blockingDialogs.size(), 1u)
		<< "first visit with a satisfied limiter should prompt the player";
	answerDialog(hero, /*yes*/ 1);

	const auto woodAfter = gameState()->players.at(PlayerColor(0)).resources[GameResID::WOOD];
	EXPECT_EQ(woodBefore - woodAfter, 1000)
		<< "quest should deduct exactly the demanded 1000 wood";
	EXPECT_EQ(findObjectAt(s.questPos), nullptr)
		<< "quest guard with subID=0 should be removed from the map after acceptance";
}
