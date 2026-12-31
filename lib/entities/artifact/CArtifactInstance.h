/*
 * CArtifactInstance.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "bonuses/CBonusSystemNode.h"
#include "callback/GameCallbackHolder.h"

struct ArtifactLocation;
class CGameState;
class CArtifactSet;

class DLL_LINKAGE CCombinedArtifactInstance : public GameCallbackHolder
{
protected:
	using GameCallbackHolder::GameCallbackHolder;

public:
	using ArtPlacementMap = std::map<const CArtifactInstance *, ArtifactPosition>;

	struct PartInfo
	{
	private:
		const CArtifactInstance * artifactPtr = nullptr;
		ArtifactInstanceID artifactID;
	public:

		PartInfo() = default;
		PartInfo(const CArtifactInstance * artifact, ArtifactPosition slot);

		ArtifactPosition slot;

		const CArtifactInstance * getArtifact() const;
		ArtifactInstanceID getArtifactID() const;

		template <typename Handler>
		void serialize(Handler & h);
	};
	void addPart(const CArtifactInstance * art, const ArtifactPosition & slot);
	// Checks if supposed part inst is part of this combined art inst
	bool isPart(const CArtifactInstance * supposedPart) const;
	bool hasParts() const;
	const std::vector<PartInfo> & getPartsInfo() const;
	void addPlacementMap(const ArtPlacementMap & placementMap);

	template <typename Handler> void serialize(Handler & h)
	{
		h & partsInfo;
	}
protected:
	std::vector<PartInfo> partsInfo;
};

class DLL_LINKAGE CScrollArtifactInstance
{
protected:
	CScrollArtifactInstance() = default;
public:
	SpellID getScrollSpellID() const;
};

class DLL_LINKAGE CGrowingArtifactInstance
{
protected:
	CGrowingArtifactInstance() = default;
public:
	void growingUp();
};

class DLL_LINKAGE CChargedArtifactInstance
{
protected:
	CChargedArtifactInstance() = default;
public:
	void discharge(const uint16_t charges);
	void addCharges(const uint16_t charges);
	uint16_t getCharges() const;
};

class DLL_LINKAGE CArtifactInstance final
	: public CBonusSystemNode, public CCombinedArtifactInstance, public CScrollArtifactInstance, public CGrowingArtifactInstance, public CChargedArtifactInstance
{
	ArtifactInstanceID id;
	ArtifactID artTypeID;

	void init();
	/// An artifact of an older save takes the values its type has now.
	void refreshInstanceBonuses();
	/// Retired Ammo Cart Stores: formats since Cart Stores carry one byte per artifact.
	/// Writers store "full" (-1); readers validate an older value and discard it.
	static constexpr int8_t LEGACY_FULL_CART_STORES = -1;
	static constexpr int8_t LEGACY_MAX_CART_STORES = 15;
	static void validateLegacyCartStores(int8_t value);

public:
	/// The hero whom this item serves today as a way to travel; see newHorizonsItemDay in TravelItems.h.
	HeroTypeID servesToday;

	CArtifactInstance(IGameInfoCallback *cb, const CArtifact * art);
	CArtifactInstance(IGameInfoCallback *cb);
	std::string nodeName() const override;
	ArtifactID getTypeId() const;
	const CArtifact * getType() const;
	ArtifactInstanceID getId() const;
	void setId(ArtifactInstanceID id);

	bool canBePutAt(const CArtifactSet * artSet, ArtifactPosition slot = ArtifactPosition::FIRST_AVAILABLE,
		bool assumeDestRemoved = false) const;
	bool isCombined() const;
	bool isScroll() const;
	
	void attachToBonusSystem(CGameState & gs);

	template <typename Handler> void serialize(Handler & h)
	{
		h & static_cast<CBonusSystemNode&>(*this);
		h & static_cast<CCombinedArtifactInstance&>(*this);
		h & artTypeID;
		h & id;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_CART_STORES))
		{
			int8_t legacyCartStores = LEGACY_FULL_CART_STORES;
			h & legacyCartStores;
			validateLegacyCartStores(legacyCartStores);
		}
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_OUTFITS))
			h & servesToday;
		else if(!h.saving)
			servesToday = HeroTypeID::NONE;

		if(!h.saving && h.loadingGamestate)
		{
			init();
			// These values are stored with the item; the last format change also changed those of the resource carts.
			if(!h.hasFeature(Handler::Version::NEW_HORIZONS_ITEM_EFFECTS))
				refreshInstanceBonuses();
		}
	}
};

template <typename Handler>
void CCombinedArtifactInstance::PartInfo::serialize(Handler & h)
{
	h & artifactID;
	h & slot;
}
