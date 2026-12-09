/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../entities/hero/NewHorizonsNecropolisCombatSpecialties.h"
#include "../entities/hero/NewHorizonsConfluxSpecialties.h"

#include "CapturedRuleSet.h"
#include "../entities/hero/NewHorizonsFactionEquipmentShop.h"
#include "../spells/NewHorizonsMetamagicDoubleCast.h"
#include "../entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../entities/hero/NewHorizonsFortressSerialization.h"
#include "../entities/hero/NewHorizonsPerkRules.h"
#include "../battle/NewHorizonsElementalAttunement.h"
#include <vector>
#include <map>
#include "../constants/EntityIdentifiers.h"
#include <stdexcept>

namespace nativeRules
{
/// Owned by one world or standalone snapshot envelope. Mutations occur only at
/// capture/import boundaries; queries return immutable admitted definitions.
class DLL_LINKAGE CapturedRulePool final
{
	std::vector<std::shared_ptr<const CapturedRuleDocument>> documents;
	std::vector<CapturedRuleSet> ruleSets;
	// Capture-boundary projections only; never consulted or mutated by queries.
	std::map<std::pair<CapturedDocumentId, HeroClassID>, CapturedDocumentId> classCapabilities;
	std::map<std::pair<CapturedDocumentId, HeroClassID>, CapturedDocumentId> classDevelopment;
	void validateSet(const CapturedRuleSet & set) const;
	// Both checks run before any table prefix is emitted.
	template<typename Handler> void validateWriterPreflight(Handler & h) const
	{
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_STRONGHOLD_SPECIALTIES))
			for(const auto & document : documents)
				if(newHorizonsHeroes::requiresStrongholdSpecialtyFormat(document->document()))
					throw std::runtime_error("Cannot write Stronghold specialty rules to an older format");
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_DUNGEON_SPECIALTIES))
			for(const auto & document : documents)
				if(newHorizonsHeroes::requiresDungeonSpecialtyFormat(document->document()))
					throw std::runtime_error("Cannot write Dungeon specialty rules to an older format");
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_FORTRESS_SPECIALTIES))
			for(const auto & document : documents)
				if(newHorizonsHeroes::requiresFortressSpecialtyFormat(document->document()))
					throw std::runtime_error("Cannot write Fortress specialty rules to an older format");
		if(h.saving)
			for(const auto & document : documents)
				newHorizonsHeroes::validateFactionEquipmentSerialization(document->document(),
					h.hasFeature(Handler::Version::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT));
	}
public:
	CapturedDocumentId intern(CapturedRuleKind kind, const JsonNode & document);
	CapturedDocumentId adopt(std::shared_ptr<const CapturedRuleDocument> document);
	CapturedDocumentId find(CapturedRuleKind kind, const JsonNode & document) const;
	CapturedDocumentId find(const CapturedRuleDocument & document) const;
	CapturedRuleSetId intern(const CapturedRuleSet & composition);
	CapturedRuleSetId find(const CapturedRuleSet & composition) const;
	std::shared_ptr<const CapturedRuleDocument> captureCapability(CapturedDocumentId world, HeroClassID heroClass);
	std::shared_ptr<const CapturedRuleDocument> captureDevelopment(CapturedDocumentId world, HeroClassID heroClass);
	const std::shared_ptr<const CapturedRuleDocument> & document(CapturedDocumentId id, CapturedRuleKind expected) const;
	const CapturedRuleSet & ruleSet(CapturedRuleSetId id) const;
	size_t documentCount() const { return documents.size(); }
	size_t ruleSetCount() const { return ruleSets.size(); }

	/// Decode and compile completely before replacing this pool. The enclosing
	/// snapshot emits this table before any map/hero references are decoded.
	template<typename Handler> void serialize(Handler & h)
	{
		validateWriterPreflight(h);
		int64_t count = static_cast<int64_t>(documents.size());
		h & count;
		if(count < 0 || count > 100000)
			throw std::runtime_error("Captured rules document table exceeds admission limit");
		CapturedRulePool candidate;
		for(int64_t index = 0; index < count; ++index)
		{
			int64_t wireKind = h.saving ? static_cast<int64_t>(documents[index]->kind()) : 0;
			h & wireKind;
			if(wireKind < 0 || wireKind > static_cast<int64_t>(CapturedRuleKind::WorldMagic))
				throw std::runtime_error("Unknown captured rule document kind");
			const auto kind = static_cast<CapturedRuleKind>(wireKind);
			const bool currentPolicies = h.hasFeature(Handler::Version::NEW_HORIZONS_DOUBLE_CAST_CHOSEN_PRAYERS);
			const bool revisedSpecialties = h.hasFeature(Handler::Version::NEW_HORIZONS_REVISED_SPECIALTIES);
			const bool sylvanAmbush = h.hasFeature(Handler::Version::NEW_HORIZONS_SYLVAN_AMBUSH);
			const bool warcast = h.hasFeature(Handler::Version::NEW_HORIZONS_WARCAST);
			const bool quartermaster = h.hasFeature(Handler::Version::NEW_HORIZONS_QUARTERMASTER);
			const bool governorOnlyStewards = h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_ONLY_STEWARDS);
			if(h.saving)
			{
				if(!h.hasFeature(Handler::Version::NEW_HORIZONS_NECROPOLIS_SPECIALTIES)
					&& newHorizonsHeroes::requiresNecropolisSpecialtyFormat(documents[index]->document()))
					throw std::runtime_error("Cannot write Necropolis specialty rules to an older format");
				if(!h.hasFeature(Handler::Version::NEW_HORIZONS_CONFLUX_SPECIALTIES)
					&& newHorizonsHeroes::requiresConfluxSpecialtyFormat(documents[index]->document()))
					throw std::runtime_error("Cannot write Conflux rules to an older format");
				if(!sylvanAmbush && newHorizonsHeroes::requiresSylvanAmbushFormat(documents[index]->document()))
					throw std::runtime_error("Cannot write Sylvan Tactics 5 rules to an older format");
				if(!h.hasFeature(Handler::Version::NEW_HORIZONS_ELEMENTAL_TIDES)
					&& newHorizonsElementalAttunement::requiresElementalTidesFormat(documents[index]->document()))
					throw std::runtime_error("Cannot write Elemental Tides rules to an older format");
				if(!warcast && newHorizonsHeroes::requiresWarcastFormat(documents[index]->document()))
					throw std::runtime_error("Cannot write Warcasting rules to an older format");
				if(!quartermaster && newHorizonsHeroes::requiresQuartermasterFormat(documents[index]->document()))
					throw std::runtime_error("Cannot write Quartermaster rules to an older format");
				if(!governorOnlyStewards && newHorizonsHeroes::requiresGovernorOnlyStewardFormat(documents[index]->document()))
					throw std::runtime_error("Cannot write governor-only steward or Grave Profiteer rules to an older format");
				if(!currentPolicies && newHorizonsMetamagic::requiresDoubleCastFormat(documents[index]->document()))
					throw std::runtime_error("Cannot write Double Cast or Chosen Prayers rules to an older format");
				if(!revisedSpecialties && newHorizonsHeroes::requiresRevisedSpecialtyFormat(documents[index]->document()))
					throw std::runtime_error("Cannot write revised specialty rules to an older format");
				h & documents[index]->document();
			}
			else
			{
				JsonNode decoded;
				h & decoded;
				newHorizonsHeroes::validateFactionEquipmentSerialization(decoded,
					h.hasFeature(Handler::Version::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT));
				if(!h.hasFeature(Handler::Version::NEW_HORIZONS_STRONGHOLD_SPECIALTIES)
					&& newHorizonsHeroes::requiresStrongholdSpecialtyFormat(decoded))
					throw std::runtime_error("Older format claims Stronghold specialty rules");
				if(!h.hasFeature(Handler::Version::NEW_HORIZONS_NECROPOLIS_SPECIALTIES)
					&& newHorizonsHeroes::requiresNecropolisSpecialtyFormat(decoded))
					throw std::runtime_error("Older format claims Necropolis specialty rules");
				if(!h.hasFeature(Handler::Version::NEW_HORIZONS_DUNGEON_SPECIALTIES)
					&& newHorizonsHeroes::requiresDungeonSpecialtyFormat(decoded))
					throw std::runtime_error("Older format claims Dungeon specialty rules");
				if(!h.hasFeature(Handler::Version::NEW_HORIZONS_FORTRESS_SPECIALTIES)
					&& newHorizonsHeroes::requiresFortressSpecialtyFormat(decoded))
					throw std::runtime_error("Older format claims Fortress specialty rules");
				if(!h.hasFeature(Handler::Version::NEW_HORIZONS_CONFLUX_SPECIALTIES)
					&& newHorizonsHeroes::requiresConfluxSpecialtyFormat(decoded))
					throw std::runtime_error("Older format claims Conflux rules");
				if(!currentPolicies && newHorizonsMetamagic::requiresDoubleCastFormat(decoded))
					throw std::runtime_error("Older format claims Double Cast or Chosen Prayers rules");
				if(!revisedSpecialties && newHorizonsHeroes::requiresRevisedSpecialtyFormat(decoded))
					throw std::runtime_error("Older format claims revised specialty rules");
				if(!sylvanAmbush && newHorizonsHeroes::requiresSylvanAmbushFormat(decoded))
					throw std::runtime_error("Older format claims Sylvan Tactics 5 rules");
				if(!h.hasFeature(Handler::Version::NEW_HORIZONS_ELEMENTAL_TIDES)
					&& newHorizonsElementalAttunement::requiresElementalTidesFormat(decoded))
					throw std::runtime_error("Older format claims Elemental Tides rules");
				if(!warcast && newHorizonsHeroes::requiresWarcastFormat(decoded))
					throw std::runtime_error("Older format claims Warcasting rules");
				if(!quartermaster && newHorizonsHeroes::requiresQuartermasterFormat(decoded))
					throw std::runtime_error("Older format claims Quartermaster rules");
				if(!governorOnlyStewards && newHorizonsHeroes::requiresGovernorOnlyStewardFormat(decoded))
					throw std::runtime_error("Older format claims governor-only steward or Grave Profiteer rules");
				if(candidate.intern(kind, decoded) != index + 1)
					throw std::runtime_error("Duplicate captured rules document identity");
			}
		}
		int64_t setCount = static_cast<int64_t>(ruleSets.size());
		h & setCount;
		if(setCount < 0 || setCount > 100000)
			throw std::runtime_error("Captured rule composition table exceeds admission limit");
		for(int64_t index = 0; index < setCount; ++index)
		{
			if(h.saving) h & ruleSets[index];
			else
			{
				CapturedRuleSet composition;
				h & composition;
				if(candidate.intern(composition) != index + 1)
					throw std::runtime_error("Duplicate captured rule composition identity");
			}
		}
		if(!h.saving) *this = std::move(candidate);
	}
};

/// Full equality includes JSON metadata: JsonNode::operator== alone excludes
/// identifier scopes and override flags and cannot establish capture identity.
DLL_LINKAGE bool equalCapturedDocuments(const JsonNode & lhs, const JsonNode & rhs);
}
