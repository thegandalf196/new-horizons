/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../mock/TinyMapGameTest.h"
#include "../../../client/windows/HeroSpecialtyPresentation.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/entities/hero/CHeroHandler.h"
#include "../../../lib/filesystem/Filesystem.h"
#include "../../../lib/modding/CModHandler.h"
#include <array>
#include <string_view>

namespace
{
struct ExpectedSpecialtyArt
{
	std::string_view hero;
	/// Stem under newHorizons/heroSpecialties, or empty when the window shows a native icon.
	std::string_view stem;
	/// Why the newest packed icon for this hero is not the one shown; empty when it is.
	/// tools/tests/test_new_horizons_specialty_art_agreement.py binds this table to the art pack.
	std::string_view reason;
};

// One row per core and New Horizons hero: what the hero window shows at a fresh default start.
constexpr std::array<ExpectedSpecialtyArt, 164> expectedSpecialtyArt = {{
	{"core:orrin", "OrrinArchery", ""},
	{"core:valeska", "ValeskaCloseQuartersDrill", ""},
	{"core:edric", "EdricAerialSupremacy", ""},
	{"core:sylvia", "SylviaLogisticsCore", ""},
	{"core:lordHaart", "LordHaartEstatesCore", ""},
	{"core:sorsha", "SorshaShieldAndSword", ""},
	{"core:christian", "ChristianRangefinder", ""},
	{"core:tyris", "TyrisLanceFormation", ""},
	{"core:rion", "RionFieldPhysician", ""},
	{"core:adela", "AdelaBless", ""},
	{"core:cuthbert", "CuthbertFrailty", ""},
	{"core:adelaide", "AdelaideFrostRing", ""},
	{"core:ingham", "InghamConsecratedTarget", ""},
	{"core:sanya", "SanyaEcumenicalScholar", ""},
	{"core:loynis", "LoynisCrusade", ""},
	{"core:caitlin", "CaitlinGoldIncome", ""},
	{"core:mephala", "MephalaArmorer", ""},
	{"core:ufretin", "UfretinRunicEndurance", ""},
	{"core:jenova", "JenovaGoldIncome", ""},
	{"core:ryland", "RylandLivingBastion", ""},
	{"core:thorgrim", "ThorgrimMasterSpellward", ""},
	{"core:ivor", "IvorForestAmbush", ""},
	{"core:clancy", "ClancyUnicornSanctuary", ""},
	{"core:kyrre", "KyrreLogistics", ""},
	{"core:coronius", "CoroniusHolyWrath", ""},
	{"core:uland", "UlandCure", ""},
	{"core:elleshar", "EllesharHighLore", ""},
	{"core:gem", "GemRestorativeSorceress", ""},
	{"core:malcom", "MalcomNaturalPhilosopher", ""},
	{"core:melodia", "MelodiaBless", ""},
	{"core:alagar", "AlagarIceBolt", ""},
	{"core:aeris", "AerisWingbeat", ""},
	{"core:piquedram", "PiquedramStoneSentinel", ""},
	{"core:thane", "ThaneSageOfTheAges", ""},
	{"core:josephine", "JosephineFieldReassembly", ""},
	{"core:neela", "NeelaArmorerCore", ""},
	{"core:torosar", "TorosarGunneryProfessor", ""},
	{"core:fafner", "FafnerSerpentsEmbrace", ""},
	{"core:rissa", "RissaMercuryIncome", ""},
	{"core:iona", "IonaWheelOfFortune", ""},
	{"core:astral", "AstralSpellSculptor", ""},
	{"core:halon", "TheodorusMeasuredVolley", "Nullifying Shot is the identity registered for Theodorus; HalonMetamagicAdept is his retired specialty"},
	{"core:serena", "SerenaArcanePreparation", ""},
	{"core:daremyth", "DaremythFortunesChild", ""},
	{"core:theodorus", "TheodorusInexhaustibleKnowledge", ""},
	{"core:solmyr", "SolmyrChainLightning", ""},
	{"core:cyra", "CyraHaste", ""},
	{"core:aine", "AineGoldIncome", ""},
	{"core:fiona", "FionaPackPursuit", ""},
	{"core:rashka", "RashkaCinderReprisal", ""},
	{"core:marius", "MariusDemonicSolidarity", ""},
	{"core:ignatius", "IgnatiusManaLeeches", ""},
	{"core:octavia", "OctaviaGoldIncome", ""},
	{"core:calh", "CalhScorchingImpact", ""},
	{"core:pyre", "PyreHellfireBattery", ""},
	{"core:nymus", "NymusCruelOverseer", ""},
	{"core:ayden", "AydenManaFurnace", ""},
	{"core:xyron", "XyronInferno", ""},
	{"core:axsis", "AxsisInfernalWellspring", ""},
	{"core:olema", "OlemaFrailty", ""},
	{"core:calid", "CalidSulfurIncome", ""},
	{"core:ash", "AshFireball", ""},
	{"core:zydar", "ZydarOvercaster", ""},
	{"core:xarfax", "XarfaxFireball", ""},
	{"core:straker", "StrakerSepulchralGrip", ""},
	{"core:vokial", "VokialBloodScent", ""},
	{"core:moandor", "MoandorGraveDust", ""},
	{"core:charna", "CharnaChillingPresence", ""},
	{"core:tamika", "TamikaDreadCavalry", ""},
	{"core:isra", "IsraGraveReaper", ""},
	{"core:clavius", "ClaviusGoldIncome", "Grave Profiteer reuses his Gold icon; released Lord of the Crypts captures borrow GalthranSkeletonLine"},
	{"core:galthran", "GalthranBoneFormation", ""},
	{"core:septienna", "", "no icon was made for Residual Life; SeptiennaPlague belonged to the retired specialty"},
	{"core:aislinn", "", "no icon was made for Earthbound Drain; AislinnMeteorShower belonged to the retired specialty"},
	{"core:sandro", "SandroDarkSavant", ""},
	{"core:nimbus", "", "no icon was made for Ancient Oaths; NimbusGraveArchivist belonged to the retired specialty"},
	{"core:thant", "", "no icon was made for Eternal Servitude; ThantReanimate belonged to the retired specialty"},
	{"core:xsi", "", "no icon was made for Unyielding Bones; XsiFrailty belonged to the retired specialty"},
	{"core:vidomina", "VidominaSoulHarvest", ""},
	{"core:nagash", "NagashHoardedPower", ""},
	{"core:lorelei", "LoreleiFeatheredFeint", ""},
	{"core:arlach", "ArlachSiegeSapper", ""},
	{"core:dace", "DaceUnbrokenChallenge", ""},
	{"core:ajit", "", "no icon was made for Mutated Brood; AjitParalyzingGaze belonged to the retired specialty"},
	{"core:damacon", "", "no icon was made for Gold Sniffer; DamaconGoldIncome belonged to the retired specialty"},
	{"core:gunnar", "", "no icon was made for Running Start; GunnarLogisticsCore belonged to the retired specialty"},
	{"core:synca", "SyncaToxicSting", ""},
	{"core:shakti", "ShaktiMassedSpears", ""},
	{"core:alamar", "", "no icon was made for Plaguebearer; AlamarResurrection belonged to the retired specialty"},
	{"core:jaegar", "JaegarRitualReserve", ""},
	{"core:malekith", "MalekithWarlocksFormula", ""},
	{"core:jeddite", "", "no icon was made for Soul Binder; JedditeResurrection belonged to the retired specialty"},
	{"core:geon", "", "no icon was made for Mindtap; GeonOccultScholar belonged to the retired specialty"},
	{"core:deemer", "", "no icon was made for Stonefall; DeemerMeteorShower belonged to the retired specialty"},
	{"core:sephinroth", "", "no icon was made for Crystallized Mana; SephinrothCrystalIncome belonged to the retired specialty"},
	{"core:darkstorn", "", "no icon was made for Iron and Shadow; DarkstornHexOfPain belonged to the retired specialty"},
	{"core:yog", "YogStaffbreaker", ""},
	{"core:gurnisson", "GurnissonHeavyBattery", ""},
	{"core:jabarkas", "JabarkasCruelVolley", ""},
	{"core:shiva", "ShivaStormWings", ""},
	{"core:gretchin", "GretchinMobPressure", ""},
	{"core:krellion", "KrellionOgreBulwark", ""},
	{"core:cragHack", "", "no icon was made for Battle Hungry; CragHackOffenseCore belonged to the retired specialty"},
	{"core:tyraxor", "TyraxorRidersExploit", ""},
	{"core:gird", "GirdPrimalFormula", ""},
	{"core:vey", "VeyOgreWarcaller", ""},
	{"core:dessa", "", "no icon was made for Vendetta; DessaLogisticsCore belonged to the retired specialty"},
	{"core:terek", "", "no icon was made for Strongman; TerekHaste belonged to the retired specialty"},
	{"core:zubin", "", "Fireball keeps the native spell icon; ZubinFocusMagic belonged to his retired Focus Magic specialty"},
	{"core:gundula", "", "no icon was made for Victor's Momentum; GundulaOffenseCore belonged to the retired specialty"},
	{"core:oris", "OrisSpiritTeacher", ""},
	{"core:saurug", "", "no icon was made for Spoils of Rage; SaurugGemsIncome belonged to the retired specialty"},
	{"core:bron", "BronPetrifyingBlood", ""},
	{"core:drakon", "DrakonGnollHarriers", ""},
	{"core:wystan", "WystanMarshSharpshooter", ""},
	{"core:tazar", "", "no icon was made for Holdout; TazarArmorerCore belonged to the retired specialty"},
	{"core:alkin", "", "no icon was made for Stone Gaze; AlkinIronHide belonged to the retired specialty"},
	{"core:korbac", "KorbacEvasiveFlight", ""},
	{"core:gerwulf", "GerwulfFieldMaintenance", ""},
	{"core:broghild", "BroghildWyvernsPrey", ""},
	{"core:mirlanda", "", "no icon was made for Withering Hex; MirlandaFrailty belonged to the retired specialty"},
	{"core:rosic", "RosicDeepTrance", ""},
	{"core:voy", "", "no icon was made for Wind Witch; VoyLogistics belonged to the retired specialty"},
	{"core:verdish", "", "no icon was made for Mending; VerdishHerbalSurgeon belonged to the retired specialty"},
	{"core:merist", "", "no icon was made for Hydra Keeper; MeristHydrasVitality belonged to the retired specialty"},
	{"core:styg", "StygMireHexer", ""},
	{"core:andra", "AndraBottomlessMind", ""},
	{"core:tiva", "", "no icon was made for Diligent Student; TivaSwampSeer belonged to the retired specialty"},
	{"core:pasis", "PasisPrismaticScreen", ""},
	{"core:thunar", "ThunarEarthshaper", ""},
	{"core:ignissa", "IgnissaEmberbrand", ""},
	{"core:lacus", "LacusUndertow", ""},
	{"core:monere", "MonerePrismaticVanguard", ""},
	{"core:erdamon", "ErdamonStonecaller", ""},
	{"core:fiur", "FiurLivingInferno", ""},
	{"core:kalt", "KaltTidalRenewal", ""},
	{"core:luna", "LunaFireWall", ""},
	{"core:brissa", "", "no icon was made for Battle-Tested; BrissaHaste belonged to the retired specialty"},
	{"core:ciele", "", "no icon was made for Avlee's Gift; CieleMagicArrow belonged to the retired specialty"},
	{"core:labetha", "", "no icon was made for Earthsinger; LabethaGuardianSpirit belonged to the retired specialty"},
	{"core:inteus", "", "no icon was made for Child of Flame; InteusCrusade belonged to the retired specialty"},
	{"core:aenain", "", "no icon was made for Storm Herald; AenainFrailty belonged to the retired specialty"},
	{"core:gelare", "", "ElandrisAncientTomes is not packed yet; GelareGoldIncome belonged to the retired specialty"},
	{"core:grindan", "", "no icon was made for Gold Nose; GrindanGoldIncome belonged to the retired specialty"},
	{"core:sirMullich", "", ""},
	{"core:adrienne", "", ""},
	{"core:catherine", "", ""},
	{"core:dracon", "", ""},
	{"core:gelu", "", ""},
	{"core:kilgor", "", ""},
	{"core:undeadHaart", "", ""},
	{"core:mutare", "", ""},
	{"core:roland", "", ""},
	{"core:mutareDrake", "", ""},
	{"core:boragus", "", ""},
	{"core:xeron", "", ""},
	{"new-horizons:vulnavia", "", "Embalmer is drawn from her hero definition's specialty images in the native frame"},
	{"core:portraitFinneas", "", ""},
	{"core:portraitGeneralKendal", "", ""},
	{"core:portraitOrdwald", "", ""},
	{"core:portraitYoungCristian", "", ""},
	{"core:portraitYoungGem", "", ""},
	{"core:portraitYoungSandro", "", ""},
	{"core:portraitYoungYog", "", ""},
}};

class NewHorizonsSpecialtyArtAgreementTest : public TinyMapGameTest
{
protected:
	// The shipped mod settings, exactly as a new game captures them.
	Services * gameServices() override { return LIBRARY; }

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
	}

	static const ExpectedSpecialtyArt * expected(const std::string & hero)
	{
		const auto found = std::ranges::find(expectedSpecialtyArt, std::string_view(hero), &ExpectedSpecialtyArt::hero);
		return found == expectedSpecialtyArt.end() ? nullptr : &*found;
	}
};

// The hero window's resolved specialty icon is the one registered for each hero's current
// specialty, through whichever presentation branch wins, and it is present in the pack.
TEST_F(NewHorizonsSpecialtyArtAgreementTest, EveryHeroWindowShowsItsRegisteredSpecialtyIcon)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
		.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), PlayerColor(0))
		.hero({8, 8, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), PlayerColor(1));
	startWithMap(std::move(builder));
	const auto & development = map()->getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS);
	const auto & magic = map()->getSettings().getValue(EGameSettings::MAGIC_NEW_HORIZONS);
	size_t checked = 0;
	for(const auto & type : LIBRARY->heroh->objects)
	{
		if(!type || (type->getModScope() != "core" && type->getModScope() != GameConstants::NEW_HORIZONS_MOD_SCOPE))
			continue;
		const auto key = type->getJsonKey();
		SCOPED_TRACE(key);
		const auto * row = expected(key);
		ASSERT_NE(row, nullptr) << "add an expectedSpecialtyArt row for " << key;
		// Pool and map heroes are live instances with captured rules, as in the hero window;
		// unavailable portraits resolve their prototype under the same captured settings.
		const CGHeroInstance * hero = map()->tryGetFromHeroPool(type->getId());
		if(!hero)
			hero = map()->getHero(type->getId());
		const auto view = hero ? heroSpecialtyPresentation(*hero)
			: heroSpecialtyPresentation(*type, development, std::nullopt, magic);
		const std::string stem = view.artwork ? view.artwork->substr(view.artwork->rfind('/') + 1) : "";
		EXPECT_EQ(stem, row->stem) << view.name;
		if(!view.artwork)
			continue;
		EXPECT_EQ(*view.artwork, "newHorizons/heroSpecialties/" + std::string(row->stem));
		for(const bool small : {false, true})
			EXPECT_TRUE(CResourceHandler::get()->existsResource(
				view.animation(small).addPrefix("SPRITES/").toType<EResType::JSON>()))
				<< view.animation(small).getOriginalName() << " is not in the art pack";
		++checked;
	}
	EXPECT_GE(checked, 100u);
}
}
