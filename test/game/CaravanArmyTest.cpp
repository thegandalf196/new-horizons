/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "CaravanTestFixture.h"
#include "../../lib/bonuses/Propagators.h"
#include "../../lib/caravan/PreparedCaravanArmy.h"

namespace caravanTest
{
TEST_F(CaravanTest, PartialShipmentPreservesExperienceMarchAndTrainingWithoutDuplicatingLocalTraits)
{
	stackExperience = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * source = origin->getStackPtr(SlotID(0));
	source->giveTotalStackExperience(115);
	source->lowerMarchLeft(7, 2800);
	newHorizonsTraining::Receipt training;
	training.drillDeadline = 9;
	training.residentRecruiter = origin->id;
	training.fieldTrained = true;
	training.admittedThroughDiplomacy(origin->id);
	source->setTrainingReceipt(training);
	auto trait = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::STACKS_SPEED,
		BonusSource::OTHER, 2, BonusSourceID());
	trait->stacking = "caravan-test-portable-trait";
	source->addNewBonus(trait);
	const auto experience = source->getTotalExperience();
	ASSERT_EQ(experience, 115);
	ASSERT_TRUE(handler->handleCaravanCommand(transfer(4)));
	ASSERT_EQ(pending().cargo.size(), 1u);
	const auto & cargo = *pending().cargo.front();
	EXPECT_EQ(source->getCount(), 7);
	EXPECT_EQ(source->getTotalExperience(), experience / 11 * 7);
	EXPECT_EQ(cargo.getTotalExperience(), experience - source->getTotalExperience());
	EXPECT_EQ(cargo.getMarchLeft(7), 2800);
	EXPECT_EQ(cargo.getTrainingReceipt().drillDeadline, 9);
	EXPECT_TRUE(cargo.getTrainingReceipt().recruitedBy(origin->id));
	EXPECT_FALSE(cargo.getTrainingReceipt().fieldTrained);
	EXPECT_EQ(source->getTrainingReceipt(), training);
	EXPECT_FALSE(std::ranges::any_of(cargo.getExportedBonusList(), [](const auto & bonus)
		{ return bonus->stacking == "caravan-test-portable-trait"; }));
	advanceUntilDelivered();
	const auto * delivered = target->getStackPtr(SlotID(0));
	ASSERT_NE(delivered, nullptr);
	EXPECT_EQ(delivered->getMarchLeft(7), 2800);
	EXPECT_TRUE(delivered->getTrainingReceipt().recruitedBy(origin->id));
	EXPECT_FALSE(std::ranges::any_of(delivered->getExportedBonusList(), [](const auto & bonus)
		{ return bonus->stacking == "caravan-test-portable-trait"; }));
}

TEST_F(CaravanTest, DeliveryTrainingConflictLeavesEarlierCargoAndDestinationUntouched)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	target->setCreature(SlotID(0), archer, 3);
	newHorizonsTraining::Receipt first;
	first.residentRecruiter = origin->id;
	first.fieldPending = true;
	target->getStackPtr(SlotID(0))->setTrainingReceipt(first);
	caravans::Caravan cargo;
	cargo.cargo.push_back(std::make_unique<CStackInstance>(gameState().get(), pikeman, 2));
	cargo.cargo.push_back(std::make_unique<CStackInstance>(gameState().get(), archer, 4));
	newHorizonsTraining::Receipt conflicting;
	conflicting.residentRecruiter = thirdTown->id;
	conflicting.fieldPending = true;
	cargo.cargo.back()->setTrainingReceipt(conflicting);
	const auto before = gameState()->saveToMemory();
	const auto * firstCargo = cargo.cargo.front().get();
	const std::array<SlotID, 2> slots{SlotID(1), SlotID(0)};
	EXPECT_THROW(caravans::PreparedCaravanArmy::deliver(*target, cargo, slots), std::runtime_error);
	EXPECT_EQ(gameState()->saveToMemory(), before);
	ASSERT_EQ(cargo.cargo.size(), 2u);
	EXPECT_EQ(cargo.cargo.front().get(), firstCargo);
	EXPECT_EQ(firstCargo->getArmy(), nullptr);
	EXPECT_EQ(cargo.cargo.back()->getTrainingReceipt(), conflicting);
}

TEST_F(CaravanTest, WholeShipmentRetainsOwnedLocalTraitsAtDelivery)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * source = origin->getStackPtr(SlotID(0));
	auto trait = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::STACKS_SPEED,
		BonusSource::OTHER, 2, BonusSourceID());
	trait->stacking = "caravan-test-whole-stack-trait";
	source->addNewBonus(trait);
	ASSERT_TRUE(handler->handleCaravanCommand(transfer(11)));
	ASSERT_EQ(pending().cargo.front().get(), source);
	advanceUntilDelivered();
	ASSERT_EQ(target->getStackPtr(SlotID(0)), source);
	EXPECT_TRUE(std::ranges::any_of(source->getExportedBonusList(), [](const auto & bonus)
		{ return bonus->stacking == "caravan-test-whole-stack-trait"; }));
}

TEST_F(CaravanTest, RemovingPropagatedKnowledgeClampsHeroPoolsInPreparedCommit)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * hero = expectAt<CGHeroInstance>({4, 25, 0});
	ASSERT_NE(hero, nullptr);
	const auto ordinaryKnowledge = hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE);
	auto knowledge = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL,
		BonusSource::OTHER, 100, BonusSourceID(), BonusSubtypeID(PrimarySkill::KNOWLEDGE));
	knowledge->propagator = std::make_shared<CPropagatorNodeType>(BonusNodeType::PLAYER);
	origin->getStackPtr(SlotID(0))->addNewBonus(knowledge);
	ASSERT_GT(hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE), ordinaryKnowledge);
	hero->initializeSpellPoints(hero->manaLimit());
	const auto before = hero->getNormalSpellPoints();
	ASSERT_TRUE(handler->handleCaravanCommand(transfer(11)));
	EXPECT_EQ(hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE), ordinaryKnowledge);
	EXPECT_LT(hero->getNormalSpellPoints(), before);
	EXPECT_EQ(hero->getNormalSpellPoints(), hero->manaLimit());
	advanceUntilDelivered();
	EXPECT_GT(hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE), ordinaryKnowledge);
	EXPECT_LT(hero->getNormalSpellPoints(), hero->manaLimit());
}

TEST_F(CaravanTest, DerivedFieldTrainingMergesIntoFullGarrisonWithoutLosingReceipt)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	target->setCreature(SlotID(0), archer, 3);
	for(int slot = 1; slot < GameConstants::ARMY_SIZE; ++slot)
		target->setCreature(SlotID(slot), CreatureID(slot == 2 ? 0 : slot + 2), 1);
	ASSERT_TRUE(handler->handleCaravanCommand(transfer(4)));
	auto & cargo = *gameState()->caravans.begin()->second.cargo.front();
	newHorizonsTraining::Receipt receipt;
	receipt.residentRecruiter = origin->id;
	receipt.fieldTrained = true;
	cargo.setTrainingReceipt(receipt);
	advanceUntilDelivered();
	EXPECT_TRUE(gameState()->caravans.empty());
	EXPECT_EQ(target->getStackCount(SlotID(0)), 7);
	EXPECT_TRUE(target->getStackPtr(SlotID(0))->getTrainingReceipt().fieldTrained);
	EXPECT_TRUE(std::ranges::any_of(target->getStackPtr(SlotID(0))->getExportedBonusList(),
		[](const auto & bonus) { return bonus->stacking == "new-horizons:fieldInstructor"; }));
}

TEST_F(CaravanTest, PropagatedAlignmentMixUsesDepartingAndArrivingGraph)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const CreatureID rogue(CreatureID::decode("core:rogue"));
	origin->setCreature(SlotID(1), pikeman, 2);
	origin->setCreature(SlotID(2), rogue, 2);
	target->setCreature(SlotID(0), rogue, 2);
	auto mix = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::NONEVIL_ALIGNMENT_MIX,
		BonusSource::OTHER, 1, BonusSourceID());
	mix->propagator = std::make_shared<CPropagatorNodeType>(BonusNodeType::TOWN);
	origin->getStackPtr(SlotID(0))->addNewBonus(mix);
	ASSERT_TRUE(origin->hasBonusOfType(BonusType::NONEVIL_ALIGNMENT_MIX));
	ASSERT_TRUE(handler->handleCaravanCommand(transfer(11)));
	EXPECT_FALSE(origin->hasBonusOfType(BonusType::NONEVIL_ALIGNMENT_MIX));
	const auto departedMorale = origin->valOfBonuses(BonusType::MORALE);
	origin->updateMoraleBonusFromArmy();
	EXPECT_EQ(origin->valOfBonuses(BonusType::MORALE), departedMorale);
	advanceUntilDelivered();
	ASSERT_TRUE(target->hasBonusOfType(BonusType::NONEVIL_ALIGNMENT_MIX));
	const auto arrivedMorale = target->valOfBonuses(BonusType::MORALE);
	target->updateMoraleBonusFromArmy();
	EXPECT_EQ(target->valOfBonuses(BonusType::MORALE), arrivedMorale);
}

namespace
{
struct GarrisonMorale
{
	int troops = 0;  ///< of one or several alignments
	int undead = 0;  ///< the debuff, 0 without it
	int bonuses = 0; ///< how many the town has from its troops
};

GarrisonMorale garrisonMorale(const CGTownInstance & town)
{
	GarrisonMorale result;
	for(const auto & bonus : town.getExportedBonusList())
		if(bonus->source == BonusSource::ARMY && bonus->type == BonusType::MORALE)
		{
			(bonus->sid == BonusSourceID(BonusCustomSource::undeadMoraleDebuff) ? result.undead : result.troops) += bonus->val;
			++result.bonuses;
		}
	return result;
}

void expectMorale(const CGTownInstance & town, int troops, int undead)
{
	const auto morale = garrisonMorale(town);
	EXPECT_EQ(morale.troops, troops);
	EXPECT_EQ(morale.undead, undead);
	EXPECT_EQ(morale.bonuses, undead ? 2 : 1);
}
}

TEST_F(CaravanTest, TwoCaravansEmptyAnUndeadGarrisonAndKeepItsMoraleRight)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const CreatureID skeleton(CreatureID::decode("core:skeleton"));
	origin->clearSlots();
	origin->setCreature(SlotID(0), skeleton, 5);
	expectMorale(*origin, 1, -1);
	auto order = transfer();
	order.transfers = {{SlotID(0), skeleton, 2}};
	ASSERT_TRUE(handler->handleCaravanCommand(order));
	expectMorale(*origin, 1, -1);
	order = transfer();
	order.transfers = {{SlotID(0), skeleton, 3}};
	ASSERT_TRUE(handler->handleCaravanCommand(order));
	EXPECT_TRUE(origin->Slots().empty());
	EXPECT_EQ(garrisonMorale(*origin).undead, 0);
	EXPECT_EQ(garrisonMorale(*origin).bonuses, 1);
	advanceUntilDelivered();
	EXPECT_EQ(troopCount(*target, skeleton), 5);
	expectMorale(*target, 1, -1);
}

TEST_F(CaravanTest, TroopsJoiningAnUndeadGarrisonAfterACaravanLeaveTheUndeadDebuffAlone)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const CreatureID skeleton(CreatureID::decode("core:skeleton"));
	origin->clearSlots();
	origin->setCreature(SlotID(0), skeleton, 5);
	auto order = transfer();
	order.transfers = {{SlotID(0), skeleton, 2}};
	ASSERT_TRUE(handler->handleCaravanCommand(order));
	origin->setCreature(SlotID(1), archer, 1);
	expectMorale(*origin, 0, -1);
	origin->eraseStack(SlotID(0));
	expectMorale(*origin, 1, 0);
}

TEST_F(CaravanTest, ExperienceOverflowRejectsDeliveryBeforeAnyCargoOrArmyChange)
{
	stackExperience = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	target->setCreature(SlotID(0), archer, 3);
	auto * receiver = target->getStackPtr(SlotID(0));
	receiver->giveTotalStackExperience(std::numeric_limits<TExpType>::max() - 2);
	caravans::Caravan cargo;
	cargo.cargo.push_back(std::make_unique<CStackInstance>(gameState().get(), archer, 4));
	cargo.cargo.front()->giveTotalStackExperience(3);
	const auto before = gameState()->saveToMemory();
	const auto * incoming = cargo.cargo.front().get();
	const std::array<SlotID, 1> slots{SlotID(0)};
	EXPECT_THROW(caravans::PreparedCaravanArmy::deliver(*target, cargo, slots), std::overflow_error);
	EXPECT_EQ(gameState()->saveToMemory(), before);
	EXPECT_EQ(cargo.cargo.front().get(), incoming);
	EXPECT_EQ(incoming->getCount(), 4);
	EXPECT_EQ(incoming->getTotalExperience(), 3);
}
}
