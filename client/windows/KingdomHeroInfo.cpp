/*
 * KingdomHeroInfo.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "SpellPointPresentation.h"
#include "CKingdomInterface.h"
#include "HeroSpecialtyPresentation.h"
#include "NewHorizonsPerkHelp.h"

#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../widgets/CComponent.h"

#include "../../lib/CSkillHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/texts/TextOperations.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "texts/CGeneralTextHandler.h"

InfoBoxAbstractHeroData::InfoBoxAbstractHeroData(InfoType Type)
	: IInfoBoxData(Type)
{
}

std::string InfoBoxAbstractHeroData::getValueText()
{
	switch (type)
	{
	case HERO_MANA:
	case HERO_PRIMARY_SKILL:
		return std::to_string(getValue());
	case HERO_EXPERIENCE:
		return TextOperations::formatMetric(getValue(), 6);
	case HERO_SPECIAL:
		return LIBRARY->generaltexth->translate("core.jktext.5");
	case HERO_SECONDARY_SKILL:
		{
			si64 value = getValue();
			if (value)
				return GAME->translator().translate("core.skilllev", value);
			else
				return "";
		}
	default:
		logGlobal->error("Invalid InfoBox info type");
	}
	return "";
}

std::string InfoBoxAbstractHeroData::getNameText()
{
	switch (type)
	{
	case HERO_PRIMARY_SKILL:
		return GAME->translator().translate("core.priskill", getSubID());
	case HERO_MANA:
		return LIBRARY->generaltexth->allTexts[387];
	case HERO_EXPERIENCE:
		return LIBRARY->generaltexth->translate("core.jktext.6");
	case HERO_SPECIAL:
		return LIBRARY->heroh->objects[getSubID()]->getSpecialtyNameTranslated();
	case HERO_SECONDARY_SKILL:
		if (getValue())
			return LIBRARY->skillh->getByIndex(getSubID())->getNameTranslated();
		else
			return "";
	default:
		logGlobal->error("Invalid InfoBox info type");
	}
	return "";
}

AnimationPath InfoBoxAbstractHeroData::getImageName(InfoBox::InfoSize size)
{
	//TODO: sizes
	switch(size)
	{
	case InfoBox::SIZE_SMALL:
		{
			switch(type)
			{
			case HERO_PRIMARY_SKILL:
			case HERO_MANA:
			case HERO_EXPERIENCE:
				return AnimationPath::builtin("PSKIL32");
			case HERO_SPECIAL:
				return AnimationPath::builtin("UN32");
			case HERO_SECONDARY_SKILL:
				return AnimationPath::builtin("SECSK32");
			default:
				assert(0);
			}
		}
	case InfoBox::SIZE_BIG:
		{
			switch(type)
			{
			case HERO_PRIMARY_SKILL:
			case HERO_MANA:
			case HERO_EXPERIENCE:
				return AnimationPath::builtin("PSKIL42");
			case HERO_SPECIAL:
				return AnimationPath::builtin("UN44");
			case HERO_SECONDARY_SKILL:
				return AnimationPath::builtin("SECSKILL");
			default:
				assert(0);
			}
		}
	default:
		assert(0);
	}
	return {};
}

std::string InfoBoxAbstractHeroData::getHoverText()
{
	//TODO: any texts here?
	return "";
}

size_t InfoBoxAbstractHeroData::getImageIndex()
{
	switch (type)
	{
	case HERO_SPECIAL:
		return LIBRARY->heroh->objects[getSubID()]->imageIndex;
	case HERO_PRIMARY_SKILL:
		return getSubID();
	case HERO_MANA:
		return 5;
	case HERO_EXPERIENCE:
		return 4;
	case HERO_SECONDARY_SKILL:
		{
			si64 value = getValue();
			if (value)
				return getSubID()*3 + value + 2;
			else
				return 0;//FIXME: Should be transparent instead of empty
		}
	default:
		assert(0);
		return 0;
	}
}

void InfoBoxAbstractHeroData::prepareMessage(std::string & text, std::shared_ptr<CComponent> & comp)
{
	comp.reset();
	switch (type)
	{
	case HERO_SPECIAL:
		text = LIBRARY->heroh->objects[getSubID()]->getSpecialtyDescriptionTranslated();
		break;
	case HERO_PRIMARY_SKILL:
		text = GAME->translator().translate("core.arraytxt", 2+getSubID());
		comp = std::make_shared<CComponent>(ComponentType::PRIM_SKILL, PrimarySkill(getSubID()), getValue());
		break;
	case HERO_MANA:
		text = LIBRARY->generaltexth->allTexts[149];
		break;
	case HERO_EXPERIENCE:
		text = LIBRARY->generaltexth->allTexts[241];
		break;
	case HERO_SECONDARY_SKILL:
		{
			si64 value = getValue();
			int  subID = getSubID();
			if(value)
			{
				text = LIBRARY->skillh->getByIndex(subID)->getDescriptionTranslated((int)value);
				comp = std::make_shared<CComponent>(ComponentType::SEC_SKILL, SecondarySkill(subID), (int)value);
			}
			break;
		}
	default:
		break;
	}
}

InfoBoxHeroData::InfoBoxHeroData(InfoType Type, const CGHeroInstance * Hero, int Index):
	InfoBoxAbstractHeroData(Type),
	hero(Hero),
	index(Index)
{
}

std::string InfoBoxHeroData::getNameText()
{
	return type == HERO_SPECIAL ? heroSpecialtyPresentation(*hero).name
		: InfoBoxAbstractHeroData::getNameText();
}

AnimationPath InfoBoxHeroData::getImageName(InfoBox::InfoSize size)
{
	return type == HERO_SPECIAL ? heroSpecialtyPresentation(*hero).animation(size == InfoBox::SIZE_SMALL)
		: InfoBoxAbstractHeroData::getImageName(size);
}

size_t InfoBoxHeroData::getImageIndex()
{
	return type == HERO_SPECIAL ? heroSpecialtyPresentation(*hero).frame()
		: InfoBoxAbstractHeroData::getImageIndex();
}

int InfoBoxHeroData::getSubID()
{
	switch(type)
	{
	case HERO_PRIMARY_SKILL:
		return index;
	case HERO_SECONDARY_SKILL:
		if(hero->secSkills.size() > index)
			return hero->secSkills[index].first.getNum();
		else
			return 0;
	case HERO_SPECIAL:
		return hero->getHeroTypeID().getNum();
	case HERO_MANA:
	case HERO_EXPERIENCE:
		return 0;
	default:
		assert(0);
		return 0;
	}
}

si64 InfoBoxHeroData::getValue()
{
	if(!hero)
		return 0;

	switch(type)
	{
	case HERO_PRIMARY_SKILL:
		return hero->getPrimSkillLevel(static_cast<PrimarySkill>(index));
	case HERO_MANA:
		return hero->getManaAvailable();
	case HERO_EXPERIENCE:
		return hero->exp;
	case HERO_SECONDARY_SKILL:
		if(hero->secSkills.size() > index)
			return hero->secSkills[index].second;
		else
			return 0;
	case HERO_SPECIAL:
		return 0;
	default:
		assert(0);
		return 0;
	}
}

std::string InfoBoxHeroData::getHoverText()
{
	switch (type)
	{
	case HERO_PRIMARY_SKILL:
	{
		MetaString hoverText;
		hoverText.appendTextID("core.heroscrn.1");
		hoverText.replaceTextID("core.priskill", index);
		return hoverText.toString(&GAME->translator());
	}
	case HERO_MANA:
		return GAME->translator().translate("core.heroscrn.22");
	case HERO_EXPERIENCE:
		return GAME->translator().translate("core.heroscrn.9");
	case HERO_SPECIAL:
		return GAME->translator().translate("core.heroscrn.27");
	case HERO_SECONDARY_SKILL:
		if (hero->secSkills.size() > index)
		{
			MetaString hoverText;
			hoverText.appendTextID("core.heroscrn.21");
			hoverText.replaceTextID("core.skilllev", hero->secSkills[index].second - 1);
			hoverText.replaceName(hero->secSkills[index].first);
			return hoverText.toString(&GAME->translator());
		}
		else
		{
			return "";
		}
	default:
		return InfoBoxAbstractHeroData::getHoverText();
	}
}

std::string InfoBoxHeroData::getValueText()
{
	if (hero)
	{
		switch (type)
		{
		case HERO_MANA:
			return spellPointPresentation::readout(hero->getManaAvailable(),
				hero->manaLimit(), hero->getBufferSpellPoints());
		case HERO_EXPERIENCE:
			return TextOperations::formatMetric(hero->exp, 6);
		}
	}
	return InfoBoxAbstractHeroData::getValueText();
}

void InfoBoxHeroData::prepareMessage(std::string & text, std::shared_ptr<CComponent> & comp)
{
	comp.reset();
	switch(type)
	{
	case HERO_SPECIAL:
		text = heroSpecialtyPresentation(*hero).description;
		break;
	case HERO_SECONDARY_SKILL:
		InfoBoxAbstractHeroData::prepareMessage(text, comp);
		if(getValue() > 0)
			text = newHorizonsPerkHelp::skillDescription(hero, SecondarySkill(getSubID()), static_cast<int>(getValue()));
		break;
	case HERO_MANA:
	{
		text = spellPointPresentation::tooltip(hero->getManaAvailable(),
			hero->manaLimit(), hero->getBufferSpellPoints());
		break;
	}
	case HERO_EXPERIENCE:
	{
		MetaString message;
		message.appendTextID("core.genrltxt.2");
		message.replaceNumber(hero->level);
		message.replaceNumber(LIBRARY->heroh->reqExp(hero->level + 1));
		message.replaceNumber(hero->exp);
		text = message.toString(&GAME->translator());
		break;
	}
	default:
		InfoBoxAbstractHeroData::prepareMessage(text, comp);
		break;
	}
}
