/*
 * AIGatewayTownTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"

#include "NullkillerTest.h"

#include "AI/Nullkiller2/Analyzers/HeroManager.h"

#include "lib/callback/IClient.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/CGTownInstance.h"
#include "lib/networkPacks/PacksForServer.h"

#include <future>

namespace
{
const PlayerColor PLAYER = PlayerColor(0);

/// Records the requests that AI sends to the server and whether the AI state lock was held at the time
class LockCheckingClient : public IClient
{
public:
	std::mutex * aiStateMutex = nullptr;
	int artifactPurchases = 0;
	int requestsUnderLock = 0;

	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor, const BattleID &, const BattleStateInfoForRetreat &) override
	{
		return std::nullopt;
	}

	int sendRequest(const CPackForServer & request, PlayerColor, bool) override
	{
		if(dynamic_cast<const BuyArtifact *>(&request))
			++artifactPurchases;

		// another thread tries the lock: std::mutex::try_lock on a mutex the calling thread owns is undefined
		const bool locked = std::async(std::launch::async, [this]()
		{
			std::unique_lock lock(*aiStateMutex, std::try_to_lock);
			return !lock.owns_lock();
		}).get();
		if(locked)
			++requestsUnderLock;

		return ++requestID;
	}

private:
	int requestID = 0;
};

class Nullkiller2_AIGatewayTown : public NullkillerTest
{
};
}

/// Sending a request retakes the game state lock, which the AI must take before the AI state lock, so requests are sent without the AI state lock
TEST_F(Nullkiller2_AIGatewayTown, sendsRequestsOfTownVisitWithoutAiStateLock)
{
	const int3 entrance(8, 10, 0);

	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false)
		.playerActive(PLAYER)
		.town({10, 10, 0}, FactionID::CASTLE, PLAYER)
		.hero(entrance + int3(1, 0, 0), HeroTypeID(0), PLAYER);
	startWithMap(std::move(builder));

	auto * town = findAll<CGTownInstance>().at(0);
	auto * hero = findHeroByOwner(PLAYER);
	ASSERT_NE(hero, nullptr);
	ASSERT_EQ(hero->getVisitedTown(), town);
	ASSERT_FALSE(hero->hasSpellbook());
	town->addBuilding(BuildingID::MAGES_GUILD_1);
	grantResources(PLAYER, GameResID::GOLD, 10000);

	LockCheckingClient client;
	auto gateway = makeGateway(PLAYER, &client);
	client.aiStateMutex = &gateway->nullkiller->aiStateMutex;
	gateway->nullkiller->heroManager->update();

	gateway->performObjectInteraction(town, NK2AI::HeroPtr(hero, gateway->cc.get()));

	EXPECT_EQ(client.artifactPurchases, 1) << "main hero without a spellbook buys one in a town with a mage guild";
	EXPECT_EQ(client.requestsUnderLock, 0);
}
