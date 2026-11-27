/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/entities/hero/NewHorizonsFortressSpecialties.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/bonuses/BonusSerializationContext.h"

namespace
{
JsonNode fortressTestRow()
{
	const std::string text = R"({
		"marshSharpshooter":{"damagePercent":10},
		"holdout":{"protectionBonusPermille":200},
		"stoneGaze":{"chanceBonusBasisPoints":500,"chanceBonusBasisPointsPerLevel":50,"maximumChanceBonusBasisPoints":1500},
		"witheringHex":{"damagePercent":3,"damagePercentPerLevel":3,"maximumDamagePercent":60},
		"hydraKeeper":{"healBasisPoints":500,"healBasisPointsPerLevel":25,"maximumHealBasisPoints":1000},
		"fortressLevelScaling":{"enabled":true}
	})";
	return JsonNode(text.data(), text.size(), "Fortress rules test");
}
}
TEST(FortressSpecialtyRules, ValidatesFractionalScalingAndRejectsInvertedCaps)
{
	auto row = fortressTestRow();
	EXPECT_NO_THROW(newHorizonsHeroes::validateFortressSpecialtyRows(row));
	row["stoneGaze"]["maximumChanceBonusBasisPoints"].Integer() = 400;
	EXPECT_THROW(newHorizonsHeroes::validateFortressSpecialtyRows(row), std::runtime_error);
}
TEST(FortressSpecialtyRules, MissingRowsRemainOptional)
{
	JsonNode row;
	row.Struct();
	EXPECT_NO_THROW(newHorizonsHeroes::validateFortressSpecialtyRows(row));
}
TEST(FortressSpecialtyRules, ScaledPoisonRefusesHistoricalCodec)
{
	Bonus scaled(BonusDuration::N_TURNS, BonusType::POISON, BonusSource::SPELL_EFFECT, 60, BonusSourceID());
	scaled.stacking = "new-horizons:broghild:scaledVenom";
	BonusSerializationContext old{true, true};
	EXPECT_THROW(newHorizonsHeroes::validateFortressBonusSerialization(scaled, old), std::runtime_error);
	old.fortressSpecialtiesSupported = true;
	EXPECT_NO_THROW(newHorizonsHeroes::validateFortressBonusSerialization(scaled, old));
}
