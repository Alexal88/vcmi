/*
 * AIGatewayMovementTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"

#include "mock/TinyH3MBuilder.h"
#include "nullkiller2/NullkillerTest.h"
#include "nullkiller2/ScriptedMovementClient.h"

#include "lib/callback/CCallback.h"
#include "lib/networkPacks/PacksForServer.h"
#include <future>

namespace
{
const PlayerColor PLAYER(0);

class Nullkiller2_AIGateway : public NullkillerTest
{
protected:
	void startGame()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false)
			.playerActive(PLAYER)
			.hero({5, 5, 0}, HeroTypeID(0), PLAYER)
			.heroGarrison({{CreatureID::ARCHER, 1}})
			.terrain(UNREACHABLE_TILE, TerrainId::ROCK);

		startWithMap(std::move(builder));
		revealMap(PLAYER);

		hero = findHeroByOwner(PLAYER);
		ASSERT_NE(hero, nullptr);
		hero->setMovementPoints(2000);

		client = std::make_unique<ScriptedMovementClient>(gameState());
		callback = makeCallback(PLAYER, client.get());
		gateway = makeGateway(callback);
		client->notify(*gateway);
	}

	NK2AI::HeroMovementResult moveHeroTo(const int3 & destination)
	{
		return gateway->moveHeroToTile(destination, NK2AI::HeroPtr(hero, callback.get()));
	}

	int3 distantDestination() const
	{
		return hero->visitablePos() + int3(4, 0, 0);
	}

	const int3 UNREACHABLE_TILE{20, 20, 0};

	std::unique_ptr<ScriptedMovementClient> client;
	std::shared_ptr<CCallback> callback;
	std::unique_ptr<NK2AI::AIGateway> gateway;
	CGHeroInstance * hero = nullptr;
};
}

TEST_F(Nullkiller2_AIGateway, stopsRouteWhenMoveConsumesLastMovementPoint)
{
	startGame();
	client->drainMovement(0);

	const auto destination = distantDestination();

	EXPECT_EQ(moveHeroTo(destination), NK2AI::HeroMovementResult::PROGRESSED);
	EXPECT_EQ(client->movementRequests, 1) << "a hero without movement points must not request further steps";
	EXPECT_EQ(hero->movementPointsRemaining(), 0);
	EXPECT_NE(hero->visitablePos(), destination);
}

TEST_F(Nullkiller2_AIGateway, stopsRouteWhenMoveLeavesFewerMovementPointsThanPlanned)
{
	startGame();
	client->drainMovement(1);

	EXPECT_EQ(moveHeroTo(distantDestination()), NK2AI::HeroMovementResult::PROGRESSED);
	EXPECT_EQ(client->movementRequests, 1) << "the server would reject a step the hero can no longer afford";
	EXPECT_EQ(hero->movementPointsRemaining(), 1);
}

TEST_F(Nullkiller2_AIGateway, stopsRouteWhenStepBecomesMoreExpensiveThanPlanned)
{
	const HeroTypeID fortressHero(112);
	const CreatureID gnoll(98);

	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false)
		.playerActive(PLAYER)
		.hero({5, 5, 0}, fortressHero, PLAYER)
		.heroGarrison({{gnoll, 1}});
	for(int x = 4; x < 10; ++x)
		builder.terrain({x, 5, 0}, TerrainId::SWAMP);

	startWithMap(std::move(builder));
	revealMap(PLAYER);
	hero = findHeroByOwner(PLAYER);
	ASSERT_NE(hero, nullptr);

	// native swamp costs 100 per step, so the first step leaves the planned 160 points
	hero->setMovementPoints(260);
	client = std::make_unique<ScriptedMovementClient>(gameState());
	client->drainMovement(160);
	// non-native unit given by a map event makes swamp cost 175
	client->afterMovement = [this]() { hero->addToSlot(SlotID(1), CreatureID::ARCHER, 1); };
	callback = makeCallback(PLAYER, client.get());
	gateway = makeGateway(callback);
	client->notify(*gateway);

	EXPECT_EQ(moveHeroTo(distantDestination()), NK2AI::HeroMovementResult::PROGRESSED);
	EXPECT_EQ(client->movementRequests, 1) << "the server would reject a step that costs more than the hero has";
}

TEST_F(Nullkiller2_AIGateway, throwsAndStopsRouteAfterFailedMovePacket)
{
	startGame();
	client->failMovement();

	const auto startPosition = hero->visitablePos();

	EXPECT_THROW(moveHeroTo(distantDestination()), NK2AI::cannotFulfillGoalException);
	EXPECT_EQ(client->movementRequests, 1) << "a rejected step must end the route";
	EXPECT_EQ(hero->visitablePos(), startPosition);
}

TEST_F(Nullkiller2_AIGateway, reportsUnreachableTileAsBlocked)
{
	startGame();

	EXPECT_EQ(moveHeroTo(UNREACHABLE_TILE), NK2AI::HeroMovementResult::BLOCKED);
	EXPECT_EQ(client->movementRequests, 0);
}

TEST_F(Nullkiller2_AIGateway, classifiesRealWorkspaceDenialBeforeAnyMovement)
{
	startGame();
	auto now = std::chrono::steady_clock::now();
	std::optional<uint64_t> headroom = 0;
	MemoryBudget budget([&] { return ProcessMemorySample{{}, {headroom, headroom ? MemorySource::Injected : MemorySource::Unknown}, now}; },
		[&] { return now; }, std::chrono::seconds(1));
	NK2AI::AIPathfinder pathfinder(gateway->nullkiller.get(), budget);
	gateway->nullkiller->heroManager->update();
	const auto heroes = gateway->nullkiller->getHeroesForPathfinding();
	EXPECT_THROW(pathfinder.updatePaths(heroes, {}), NK2AI::PathfindingAllocationFailure);
	EXPECT_EQ(client->movementRequests, 0);
	EXPECT_EQ(budget.observe().pendingBytes, 0);
	pathfinder.releaseWorkspace();
	headroom.reset();
	EXPECT_NO_THROW(pathfinder.updatePaths(heroes, {}));
	EXPECT_FALSE(pathfinder.getPathInfo(distantDestination()).empty());
}

namespace
{
class TurnRecordingClient : public ScriptedMovementClient
{
public:
	using ScriptedMovementClient::ScriptedMovementClient;
	NK2AI::AIGateway * receiver = nullptr;
	int endRequests = 0;
	int questionsAtEnd = 0;
	bool failEnd = false;
	int sendRequest(const CPackForServer & request, PlayerColor player, bool wait) override
	{
		if(dynamic_cast<const EndTurn *>(&request))
		{
			++endRequests;
			if(failEnd)
				throw std::bad_alloc();
			questionsAtEnd = receiver->status.getQuestionsCount();
			if(questionsAtEnd)
				return endRequests;
			receiver->status.madeTurn();
			return endRequests;
		}
		return ScriptedMovementClient::sendRequest(request, player, wait);
	}
};

class AllocationFailingPlanner : public NK2AI::Nullkiller
{
public:
	int calls = 0;
	int failures = 1;
	CGHeroInstance * movingHero = nullptr;
	bool workspaceFailure = true;
	bool interruptBeforeThrow = false;
	bool leavePendingQuestion = false;
	std::promise<void> questionCreated;
	void makeTurn() override
	{
		++calls;
		if(movingHero && calls == 1)
		{
			turnActionsStarted = true;
			cc->moveHero(movingHero, movingHero->pos + int3(1, 0, 0), false);
		}
		if(calls <= failures)
		{
			if(leavePendingQuestion)
			{
				aiGw->status.addQuestion(QuestionID(55), "pending allocation-failure question");
				aiGw->status.attemptedAnsweringQuestion(QuestionID(55), 1);
				questionCreated.set_value();
			}
			if(interruptBeforeThrow)
				makingTurnInterruption.interruptThread();
			if(workspaceFailure)
				throw NK2AI::PathfindingAllocationFailure();
			throw std::bad_alloc();
		}
	}
};

class Nullkiller2_TurnAllocationRecovery : public NullkillerTest
{
protected:
	void start()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PLAYER).hero({5, 5, 0}, HeroTypeID(0), PLAYER);
		startWithMap(std::move(builder));
		revealMap(PLAYER);
		client = std::make_unique<TurnRecordingClient>(gameState());
		auto callback = makeCallback(PLAYER, client.get());
		gateway = makeGateway(callback);
		auto scripted = std::make_unique<AllocationFailingPlanner>();
		scripted->init(callback, gateway.get());
		planner = scripted.get();
		gateway->nullkiller = std::move(scripted);
		client->receiver = gateway.get();
		client->notify(*gateway);
		gateway->status.startedTurn();
	}
	std::unique_ptr<TurnRecordingClient> client;
	std::unique_ptr<NK2AI::AIGateway> gateway;
	AllocationFailingPlanner * planner = nullptr;
};
}

TEST_F(Nullkiller2_TurnAllocationRecovery, retriesPreActionWorkspaceFailureOnlyOnce)
{
	start();
	EXPECT_NO_THROW(runGatewayTurn(*gateway));
	EXPECT_EQ(planner->calls, 2);
	EXPECT_EQ(client->endRequests, 1);
	EXPECT_EQ(client->movementRequests, 0);
	EXPECT_FALSE(gateway->status.haveTurn());
}

TEST_F(Nullkiller2_TurnAllocationRecovery, persistentFailureCancelsWithoutUnboundedRetry)
{
	start();
	planner->failures = 10;
	EXPECT_NO_THROW(runGatewayTurn(*gateway));
	EXPECT_EQ(planner->calls, 2);
	EXPECT_EQ(client->endRequests, 1);
}

TEST_F(Nullkiller2_TurnAllocationRecovery, postActionFailureDoesNotReplayMovement)
{
	start();
	auto * hero = findHeroByOwner(PLAYER);
	ASSERT_NE(hero, nullptr);
	planner->movingHero = hero;
	const auto original = hero->visitablePos();
	EXPECT_NO_THROW(runGatewayTurn(*gateway));
	EXPECT_EQ(planner->calls, 1);
	EXPECT_EQ(client->movementRequests, 1);
	EXPECT_EQ(hero->visitablePos(), original + int3(1, 0, 0));
	EXPECT_EQ(client->endRequests, 1);
}

TEST_F(Nullkiller2_TurnAllocationRecovery, unrelatedFailureAndFailedCancellationAreNotRetried)
{
	start();
	planner->workspaceFailure = false;
	client->failEnd = true;
	EXPECT_NO_THROW(runGatewayTurn(*gateway));
	EXPECT_EQ(planner->calls, 1);
	EXPECT_EQ(client->endRequests, 1);
	EXPECT_TRUE(gateway->status.haveTurn());
}

TEST_F(Nullkiller2_TurnAllocationRecovery, interruptionBetweenFailureAndRetryLeavesCancellationToCaller)
{
	start();
	planner->interruptBeforeThrow = true;
	EXPECT_NO_THROW(runGatewayTurn(*gateway));
	EXPECT_EQ(planner->calls, 1);
	EXPECT_EQ(client->endRequests, 0);
	EXPECT_TRUE(gateway->status.haveTurn());
}

TEST_F(Nullkiller2_TurnAllocationRecovery, cancellationWaitsForPendingQueryBeforeEndingTurn)
{
	start();
	planner->movingHero = findHeroByOwner(PLAYER);
	ASSERT_NE(planner->movingHero, nullptr);
	planner->leavePendingQuestion = true;
	auto created = planner->questionCreated.get_future();
	auto unlock = vstd::makeUnlockSharedGuard(CGameState::mutex);
	auto finished = std::async(std::launch::async, [&] { gateway->makeTurn(); });
	const auto ready = created.wait_for(std::chrono::seconds(2));
	EXPECT_EQ(ready, std::future_status::ready);
	if(ready == std::future_status::ready)
	{
		EXPECT_EQ(finished.wait_for(std::chrono::milliseconds(100)), std::future_status::timeout);
		gateway->status.receivedAnswerConfirmation(1, 1);
	}
	else
		planner->makingTurnInterruption.interruptThread();
	finished.get();
	EXPECT_EQ(planner->calls, 1);
	EXPECT_EQ(client->movementRequests, 1);
	EXPECT_EQ(client->endRequests, 1);
	EXPECT_EQ(client->questionsAtEnd, 0);
	EXPECT_FALSE(gateway->status.haveTurn());
}
