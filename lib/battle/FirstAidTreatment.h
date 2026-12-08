/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../constants/EntityIdentifiers.h"
#include "../bonuses/Bonus.h"
#include <vector>
#include <cstdint>
#include <optional>
class CGHeroInstance;
class CBattleInfoCallback;
namespace battle { class Unit; }
namespace newHorizonsEquipment
{
enum class TentTreatmentOrigin : uint8_t
{
	PRIMARY,
	TRIAGE
};

DLL_LINKAGE bool usesSharedTentTreatment(const CGHeroInstance * hero);
/// The value faction Tent treatment and riders scale with: the commanding hero's Supply.
DLL_LINKAGE int tentScaling(const CGHeroInstance * hero);
DLL_LINKAGE int tentMagicalCleanseLimit(int supply);
struct DLL_LINKAGE TentCleansePlan
{
	std::vector<Bonus> removed;
	bool storedPoison = false;
	bool empty() const { return removed.empty() && !storedPoison; }
};
DLL_LINKAGE TentCleansePlan tentIntrinsicCleanse(const CBattleInfoCallback & battle,
	const battle::Unit * healer, const battle::Unit * patient);
/// Final raw output after the reduced-activation stage. Castle supply adds
/// a fraction of the Supply-zero base, before that stage.
DLL_LINKAGE int64_t tentRawTreatment(FactionID faction, int siege, int outputPercent,
	bool royalSupply = false, bool halfLiving = false, int specialtyPercent = 0);
/// One pool: reserve surviving wounds, then strengthen only its remainder.
DLL_LINKAGE int64_t tentPoolWithCasualtyBonus(int64_t pool, int64_t survivingWounds, int bonusPercent);
/// Direct-only specialty coefficient; offered manufacture supports inventory previews.
DLL_LINKAGE int tentDirectTreatmentPercent(const CGHeroInstance * hero, FactionID faction, bool wounded);
/// In battle, the Castle Cart's addition requires the Cart to stand; previews without a battle read the equipment.
DLL_LINKAGE std::optional<int64_t> typedTentOutput(const CGHeroInstance * hero,
	int outputPercent, bool creatureTreatment, const battle::Unit * target = nullptr, const CBattleInfoCallback * battle = nullptr);
DLL_LINKAGE bool eligibleTentPatient(const CBattleInfoCallback & battle,
	const battle::Unit * healer, const battle::Unit * patient);
}
