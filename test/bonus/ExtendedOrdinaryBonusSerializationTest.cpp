/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../server/battles/BattleTestFixture.h"
#include "../server/battles/FullGameSnapshotTypes.h"
#include "../../lib/gameState/ReplayLog.h"
#include "../../lib/battle/NewHorizonsCreatureBurn.h"
#include "../../lib/battle/NewHorizonsInfernoStrikeDebuffs.h"
#include "../../lib/battle/NewHorizonsChargeSpecialties.h"
#include "../../lib/battle/NewHorizonsCoordinatedMarks.h"
#include "../../lib/battle/NewHorizonsReactiveDefense.h"
#include "../../lib/battle/NewHorizonsGnollHarriers.h"
#include "../../lib/battle/NewHorizonsPrismaticVanguard.h"
#include "../../lib/battle/NewHorizonsGraveDust.h"
#include "../../lib/battle/BattleEffectExchange.h"
#include "../../lib/bonuses/BonusList.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include <array>

namespace extendedOrdinaryBonusSerializationTest
{

namespace
{
using Version = ESerializationVersion;
constexpr auto admitted = Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES;
constexpr std::array oldVersions{Version::NEW_HORIZONS_ORDINARY_MAINTENANCE_SPECIALTIES,
	Version::NEW_HORIZONS_ORDINARY_MACHINE_SPECIALTIES, Version::NEW_HORIZONS_ORDINARY_COMBAT_SPECIALTIES};
Bonus ordinary()
{
	return Bonus(BonusDuration::PERMANENT, BonusType::STACKS_SPEED, BonusSource::OTHER, 2, BonusSourceID());
}
Bonus status(const char * hero, const char * name, BonusDuration::Type duration, int value)
{
	Bonus result(duration, BonusType::NONE, BonusSource::HERO_SPECIAL, value,
		BonusSourceID(HeroTypeID(HeroTypeID::decode(hero))));
	result.stacking = std::string("new-horizons:ordinary-creature-specialty:") + hero + ":" + name;
	result.statusIdentity = name; result.valType = BonusValueType::BASE_NUMBER;
	result.statusTags = {BonusStatusTag::NON_TRANSFERABLE};
	return result;
}
std::vector<Bonus> markers()
{
	std::vector<Bonus> result;
	for(const bool nymus : {false, true})
	{
		auto b = status(nymus ? "core:nymus" : "core:calh", nymus ? "cruelOverseer" : "scorchingImpact",
			BonusDuration::STACK_ACTIVATION, nymus ? -3 : 20);
		b.type = nymus ? BonusType::PRIMARY_SKILL : BonusType::GENERAL_ATTACK_REDUCTION;
		if(nymus) { b.subtype = PrimarySkill::DEFENSE; b.valType = BonusValueType::ADDITIVE_VALUE; }
		b.statusTags = {BonusStatusTag::DEBUFF, BonusStatusTag::NON_TRANSFERABLE};
		result.push_back(b);
	}
	auto lance = status("core:tyris", "lanceFormation", BonusDuration::UNTIL_NEXT_CREATURE_ACTIVATION, 1);
	lance.type = BonusType::PRIMARY_SKILL; lance.subtype = PrimarySkill::DEFENSE;
	lance.valType = BonusValueType::ADDITIVE_VALUE; result.push_back(lance);
	for(const bool feather : {false, true})
	{
		auto b = status(feather ? "core:lorelei" : "core:ingham", feather ? "featheredFeint" : "consecratedTarget",
			BonusDuration::N_TURNS, 20);
		b.turnsRemain = 1; b.statusTags = {BonusStatusTag::DEBUFF, BonusStatusTag::NON_TRANSFERABLE};
		b.parameters = std::make_shared<BonusParameters>(std::vector<int32_t>{0, 7}); result.push_back(b);
	}
	auto solidarity = status("core:marius", "demonicSolidarity", BonusDuration::UNTIL_NEXT_CREATURE_ACTIVATION, 20);
	solidarity.type = BonusType::GENERAL_DAMAGE_REDUCTION; solidarity.subtype = BonusCustomSubtype::damageTypeAll;
	result.push_back(solidarity);
	auto spent = status("core:alkin", "ironHideSpent", BonusDuration::N_TURNS, 1);
	spent.turnsRemain = 1; result.push_back(spent);
	for(const auto * hero : {"core:rashka", "core:ignissa"})
		result.push_back(newHorizonsCreatureBurn::marker(HeroTypeID(HeroTypeID::decode(hero)), 7, 1));
	auto moved = ordinary(); moved.duration = BonusDuration::UNTIL_NEXT_CREATURE_ACTIVATION;
	moved.type = BonusType::NONE; moved.val = 1; moved.valType = BonusValueType::BASE_NUMBER; moved.stacking = "new-horizons:latest-voluntary-movement";
	moved.statusIdentity = "latestVoluntaryMovement"; moved.statusTags = {BonusStatusTag::NON_TRANSFERABLE};
	result.push_back(moved);
	for(const bool active : {false, true})
	{
		auto b = status("core:monere", "prismaticVanguard", active ? BonusDuration::STACK_ACTIVATION : BonusDuration::ONE_BATTLE, 20);
		if(!active) b.statusIdentity = "prismaticVanguardPending";
		result.push_back(b);
	}
	for(const auto & b : newHorizonsGraveDust::records(5000, PlayerColor(0))) result.push_back(b);
	return result;
}
std::shared_ptr<BonusParameters> owned(std::shared_ptr<const Bonus> child)
{
	BonusParametersOnCombatEvent value;
	value.effects.push_back(BonusParametersOnCombatEvent::CombatEffectBonus{std::move(child), false});
	return std::make_shared<BonusParameters>(value);
}
template<class T> std::vector<std::byte> encode(T & source, Version version)
{
	CMemorySerializer wire; wire.oser.version = version; wire.oser & source; return wire.extractBuffer();
}
template<class T> void rejectPrefix(T & source, Version version)
{
	CMemorySerializer wire; wire.oser.version = version;
	EXPECT_THROW(wire.oser & source, std::exception);
	EXPECT_TRUE(wire.extractBuffer().empty());
}
class ExtendedOrdinaryBonusSerializationTest : public BattleTestFixture {};
TEST_F(ExtendedOrdinaryBonusSerializationTest, MalformedReservedShapesRejectBeforeBarePrefixesAtBothEpochs)
{
	startGame();
	for(auto source : markers())
	{
		SCOPED_TRACE(source.stacking); source.turnsRemain = 5;
		for(const auto version : {oldVersions.back(), admitted}) rejectPrefix(source, version);
	}
}
TEST_F(ExtendedOrdinaryBonusSerializationTest, CommanderAndAllThreeChangeListsProtectOuterPrefixes)
{
	startGame();
	for(const auto & marker : markers())
	{
		auto root = ordinary(); root.parameters = owned(std::make_shared<Bonus>(marker));
		for(const auto & payload : {marker, root})
		{
			SetCommanderProperty commander; commander.which = SetCommanderProperty::BONUS;
			commander.accumulatedBonus = payload;
			EXPECT_NO_THROW(encode(commander, admitted));
			for(int list = 0; list < 3; ++list)
			{
				SetStackEffect change; change.battleID = BattleID(0);
				auto * target = list == 0 ? &change.toAdd : list == 1 ? &change.toUpdate : &change.toRemove;
				target->emplace_back(7, std::vector<Bonus>{payload});
				EXPECT_NO_THROW(encode(change, admitted));
			}
		}
	}
}
TEST_F(ExtendedOrdinaryBonusSerializationTest, ReplayReaderUsesPayloadVersionAndRefusesNewMarkersStampedLegacy)
{
	startGame();
	for(const auto & marker : markers())
	{
		SetStackEffect packet; packet.battleID = BattleID(0);
		packet.toAdd.emplace_back(7, std::vector<Bonus>{marker});
		const CPackForClient * base = &packet;
		ReplayPayload payload(encode(base, admitted), oldVersions.back());
		EXPECT_THROW(ReplayPackSerializer::read(payload, gameState().get()), std::runtime_error);
	}
	SetStackEffect legacy; legacy.battleID = BattleID(0);
	legacy.toAdd.emplace_back(7, std::vector<Bonus>{ordinary()});
	const auto payload = ReplayPackSerializer::write(legacy);
	EXPECT_NO_THROW(ReplayPackSerializer::read(payload, gameState().get()));
}
// Frozen pre-fastpath behavior: preserve classification and exception text.
bool originalExtendedClassification(const Bonus & bonus)
{
	return newHorizonsInfernoStrikeDebuffs::isEffect(&bonus)
		|| newHorizonsChargeSpecialties::isLanceFormation(&bonus)
		|| newHorizonsCoordinatedMarks::isMark(&bonus)
		|| newHorizonsReactiveDefense::isSolidarityProtection(&bonus)
		|| newHorizonsReactiveDefense::isIronHideSpent(&bonus)
		|| newHorizonsCreatureBurn::isBurn(&bonus)
		|| newHorizonsGnollHarriers::isMovementHistory(&bonus)
		|| newHorizonsPrismaticVanguard::isEffect(&bonus)
		|| newHorizonsGraveDust::validateRecord(bonus);
}
std::pair<int, std::string> classificationOutcome(const Bonus & bonus, bool original)
{
	try
	{
		return {original ? originalExtendedClassification(bonus) : bonus.isExtendedOrdinarySpecialtyEffect(), {}};
	}
	catch(const std::invalid_argument & error) { return {2, error.what()}; }
	catch(const std::runtime_error & error) { return {3, error.what()}; }
}
TEST_F(ExtendedOrdinaryBonusSerializationTest, EmptyIdentityKeepsOrdinaryRecordsAndTypedHealingValidation)
{
	for(const auto source : {BonusSource::OTHER, BonusSource::HERO_SPECIAL,
		BonusSource::CREATURE_ABILITY, BonusSource::SPELL_EFFECT})
	{
		auto plain = ordinary();
		plain.source = source;
		EXPECT_FALSE(plain.isExtendedOrdinarySpecialtyEffect());
		EXPECT_EQ(classificationOutcome(plain, false), classificationOutcome(plain, true));
	}
	for(const int value : {-1, 0, 1, 10'000, 10'001})
	{
		auto healing = ordinary();
		healing.type = BonusType::HEALING_RECEIVED_REDUCTION_BASIS_POINTS;
		healing.valType = BonusValueType::BASE_NUMBER;
		healing.val = value;
		EXPECT_EQ(classificationOutcome(healing, false), classificationOutcome(healing, true));
		if(value < 0 || value > 10'000)
			EXPECT_THROW(healing.isExtendedOrdinarySpecialtyEffect(), std::invalid_argument);
		else
			EXPECT_FALSE(healing.isExtendedOrdinarySpecialtyEffect());
	}
	auto wrongType = ordinary();
	wrongType.type = BonusType::HEALING_RECEIVED_REDUCTION_BASIS_POINTS;
	wrongType.valType = BonusValueType::ADDITIVE_VALUE;
	EXPECT_THROW(wrongType.isExtendedOrdinarySpecialtyEffect(), std::invalid_argument);
}
TEST_F(ExtendedOrdinaryBonusSerializationTest, EmptyIdentityCannotHideReservedOrTypedGraveDust)
{
	auto reserved = ordinary();
	reserved.sid = BonusSourceID(BonusCustomSource::newHorizonsGraveDust);
	EXPECT_THROW(reserved.isExtendedOrdinarySpecialtyEffect(), std::invalid_argument);
	EXPECT_EQ(classificationOutcome(reserved, false), classificationOutcome(reserved, true));
	auto typed = newHorizonsGraveDust::records(5000, PlayerColor(0)).front();
	typed.stacking.clear();
	typed.statusIdentity.clear();
	typed.source = BonusSource::ARTIFACT;
	typed.sid = BonusSourceID(); // Only typed parameters claim Grave Dust now.
	EXPECT_THROW(typed.isExtendedOrdinarySpecialtyEffect(), std::invalid_argument);
	EXPECT_EQ(classificationOutcome(typed, false), classificationOutcome(typed, true));
	for(auto record : newHorizonsGraveDust::records(5000, PlayerColor(0)))
	{
		record.stacking.clear();
		record.statusIdentity.clear();
		EXPECT_THROW(record.isExtendedOrdinarySpecialtyEffect(), std::invalid_argument);
		EXPECT_EQ(classificationOutcome(record, false), classificationOutcome(record, true));
	}
}
TEST_F(ExtendedOrdinaryBonusSerializationTest, NamedHalfNamedAndMalformedMarkersKeepFrozenClassification)
{
	startGame();
	for(const auto & original : markers())
		for(int edit = 0; edit < 5; ++edit)
		{
			auto record = original;
			if(edit == 1) record.stacking.clear();
			if(edit == 2) record.statusIdentity.clear();
			if(edit == 3) { record.stacking.clear(); record.statusIdentity.clear(); }
			if(edit == 4) record.source = BonusSource::ARTIFACT;
			SCOPED_TRACE(original.stacking + " edit=" + std::to_string(edit));
			EXPECT_EQ(classificationOutcome(record, false), classificationOutcome(record, true));
		}
}
}
}
