/*
 * UnitActionOptionsTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"

#include "../mock/BattleFake.h"
#include "../mock/mock_battle_Unit.h"

#include "../../lib/battle/actions/ActionOption.h"
#include "../../lib/battle/actions/BattleActionType.h"
#include "../../lib/battle/actions/ScriptedBattleActionType.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/bonuses/BonusList.h"

namespace test
{
using namespace ::testing;

namespace
{
/// Scripted action type whose rules allow every option
class AllowingScriptedAction : public ScriptedBattleActionType
{
public:
	explicit AllowingScriptedAction(ScriptedBattleActionConfig config)
		: ScriptedBattleActionType(BattleActionID(100), std::move(config))
	{
	}

	void apply(IBattleActionEnvironment &, const CBattleInfoCallback &, const BattleAction &) const override
	{
	}

protected:
	bool isAvailable(const CBattleInfoCallback &, const battle::Unit &, const ActionOption &, const BonusList &) const override
	{
		return true;
	}

	bool validateRules(const CBattleInfoCallback &, const BattleAction &, const BonusList &, spells::Problem &) const override
	{
		return true;
	}
};
}

/// Options that unit action types collect from the bonuses of the acting unit
class UnitActionOptionsTest : public Test
{
public:
	NiceMock<battle::BattleFake> battle;
	StrictMock<UnitMock> unit;

	void SetUp() override
	{
		ON_CALL(battle, getTacticDist()).WillByDefault(Return(0));
		EXPECT_CALL(battle, getTacticDist()).Times(AnyNumber());
		EXPECT_CALL(unit, canCast()).WillRepeatedly(Return(true));
	}

	/// The unit builds a new bonus list for each query and keeps no reference to it, as a unit state of a battle simulation does.
	/// The list is cleared once the last pointer to it is released, instead of freed, so a read after release finds it empty
	void giveBonusInListBuiltPerQuery(const std::shared_ptr<Bonus> & bonus)
	{
		EXPECT_CALL(unit, getAllBonuses(_, _)).WillRepeatedly([this, bonus](const CSelector & selector, const std::string &)
		{
			auto list = std::make_shared<BonusList>();
			if(selector(bonus.get()))
				list->push_back(bonus);
			releasedLists.push_back(list);
			return TConstBonusListPtr(list.get(), [](const BonusList * released) { const_cast<BonusList *>(released)->clear(); });
		});
	}

	std::vector<ActionOption> optionsOf(const BattleActionType & type)
	{
		std::vector<ActionOption> options;
		type.collectOptions(battle, unit, options);
		return options;
	}

	static std::shared_ptr<Bonus> spellBonus(BonusType type, SpellID spell)
	{
		return std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::CREATURE_ABILITY, 0, BonusSourceID(), BonusSubtypeID(spell));
	}

private:
	std::vector<std::shared_ptr<BonusList>> releasedLists;
};

TEST_F(UnitActionOptionsTest, unitSpellOfSpellcasterBonus)
{
	giveBonusInListBuiltPerQuery(spellBonus(BonusType::SPELLCASTER, SpellID::PROTECTION_FROM_AIR));

	const auto options = optionsOf(*BattleActionType::find(BattleActionID::UNIT_SPELL));

	ASSERT_EQ(options.size(), 1);
	EXPECT_EQ(options.front().spell, SpellID(SpellID::PROTECTION_FROM_AIR));
}

TEST_F(UnitActionOptionsTest, adjacentSpellOfAdjacentSpellcasterBonus)
{
	giveBonusInListBuiltPerQuery(spellBonus(BonusType::ADJACENT_SPELLCASTER, SpellID::CURE));

	const auto options = optionsOf(*BattleActionType::find(BattleActionID::ADJACENT_SPELL));

	ASSERT_EQ(options.size(), 1);
	EXPECT_EQ(options.front().spell, SpellID(SpellID::CURE));
}

TEST_F(UnitActionOptionsTest, scriptedActionOfTriggerBonus)
{
	ScriptedBattleActionConfig config;
	config.triggers.push_back(BonusType::SPELLCASTER);
	const AllowingScriptedAction type(config);
	const auto bonus = spellBonus(BonusType::SPELLCASTER, SpellID::BLESS);
	giveBonusInListBuiltPerQuery(bonus);

	const auto options = optionsOf(type);
	ASSERT_EQ(options.size(), 1);
	EXPECT_EQ(options.front().subtype, bonus->subtype);

	const auto triggers = type.getTriggerBonuses(unit, bonus->subtype, true);
	ASSERT_NE(triggers, nullptr);
	EXPECT_EQ(triggers->size(), 1);
}

}
