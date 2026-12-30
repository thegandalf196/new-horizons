/*
 * ESerializationVersion.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

/// This enumeration controls save compatibility support.
/// - 'MINIMAL' represents the oldest supported version counter. A saved game can be loaded if its version is at least 'MINIMAL'.
/// - 'CURRENT' represents the current save version. Saved games are created using the 'CURRENT' version.
///
/// To make a save-breaking change:
/// - change 'MINIMAL' to a value higher than 'CURRENT'
/// - remove all keys in enumeration between 'MINIMAL' and 'CURRENT' as well as all their usage (will be detected by compiler)
/// - change 'CURRENT' to 'CURRENT = MINIMAL'
///
/// To make a non-breaking change:
/// - add new enumeration value before 'CURRENT'
/// - change 'CURRENT' to 'CURRENT = NEW_TEST_KEY'.
///
/// To check for version in serialize() call use form
/// if (h.hasFeature(Handler::Version::NEW_TEST_KEY))
///     h & newKey; // loading/saving save of a new version
/// else
///     newKey = saneDefaultValue; // loading of old save
enum class ESerializationVersion : int32_t
{
	NONE = 0,

	HOTA_MAP_STACK_COUNT = 893, // support Hota 1.7 stack count feature

	HOTA_MAP_FORMAT_EXTENSIONS, // support multiple Hota 1.7 map format features
	SPELL_RESEARCH_IMPROVEMENTS, // support counting past spell rerolls
	NAME_MAP_LAYERS, // name map layers
	HOTA_MAP_FORMAT_EXTENSIONS_2, // more Hota 1.7 map format features
	TIMER_MOVEMENT_POINTS, // movement points for timer
	REWARDABLE_EXTENSIONS_2 = 900, // movement points limiter for rewardables
	BONUS_TRIGGER, // bonus that allows triggered effects in combat
	CUSTOM_GARRISON_TITLE, // GarrisonDialog pack now has custom title parameter
	REWARDABLE_RESET_CALENDAR = 904, // rewardable reset period split into days/weeks/months
	CONTROL_LOSS_TRACKING, // track when players ever controlled special defeat-condition objects
	QUEST_REWORK, // quest objects reshape: persist requiredKeys / allowedDifficulties limiter fields, quest-log identity (object or keymaster-colour type)
	HERO_SPECIALTY_ROUNDING, // DivideStackLevelUpdater carries hero level for H3-correct specialty rounding
	MAP_GEN_LEVEL_MAP_LAYERS, // CMapGenOptions per-level map layer IDs
	RETREAT_PERMISSION_BONUSES, // BATTLE_NO_FLEEING replaced by BATTLE_CAN_FLEE, escape tunnel provides bonus instead of hardcoded effect
	SCRIPT_VARIABLES, // per-map script variable storage (mod-namespaced key/value store)
	GAME_REPLAY_RECORDING, // recording of the game (and the battle ID counter it needs), stored in the savegame
	COMBAT_ABILITY_SCRIPTS, // combat abilities that became combat scripts are converted on load; spell effects and combat scripts share one registry, so bonus subtype saves the script as a string
	GAME_SESSION_DIRECTORY, // persistent per-game save directory and campaign start time
	SCENARIO_EVENT_JOURNAL, // per-player history of triggered scenario event messages and components
	MUTARE_DRAKE_OVERRIDE, // campaign header stores hero type override used for Mutare Drake crossover bonus targeting
	TOWN_NAME_TEXT_ID, // renaming a town registers the new name in the map text container instead of storing free-form text
	RECORD_TEXTS_METASTRING, // highscore scenario name and statistics map name are stored unresolved, to be rendered by the reader

	TOWN_CUSTOM_INITIAL_GARRISON, // preserve map-authored initial town armies, including explicit empty armies
	HERO_COMMANDS, // versioned per-game combat rules, action budget and battle Doctrines
	NEW_HORIZONS_MAGIC, // saved school/membership rules and stable school serialization
	NEW_HORIZONS_HERO_GROWTH, // saved world/hero profiles, scaled ratings and primary gains
	NEW_HORIZONS_CAPABILITIES, // independent saved leadership/siege world and hero identity
	NEW_HORIZONS_MASTERIES, // saved post-Expert eligibility, pending offers and chosen effects
	NEW_HORIZONS_CREATURE_CATEGORIES, // independent explicit world/battle category snapshots

	NEW_HORIZONS_LOGISTICS_MASTERIES, // two-family pre-gain eligibility and pending choices

	NEW_HORIZONS_TARGETED_COMMANDS, // exact target/cohort/premium and v2 combat rules
	NEW_HORIZONS_PERKS = 928, // saved generic New Horizons skill/perk registry and hero selections
	NEW_HORIZONS_PERK_OFFERS, // combined level-up perk candidates and replicated selections
	NEW_HORIZONS_SELECTIVE_DISPEL, // optional Sorcery Dispel mode carried by battle actions
	NEW_HORIZONS_CANONICAL_ORDERS = 933, // authoritative state for the eight canonical Orders
	NEW_HORIZONS_TIME_STOP_HERO_ACTION_PASS = 940, // replicated server-authored stopped-stack Hero Action pass
	NEW_HORIZONS_SYLVAN_LUCK = 942, // authoritative per-stack fortune history and round protection
	NEW_HORIZONS_SYLVAN_FORTUNE_EFFECTS, // activation-scoped fortune gifts and lucky recovery
	NEW_HORIZONS_PERFECT_MOMENT, // explicit one-strike declaration and saved expenditure
	NEW_HORIZONS_MYSTIC_POND_RESULTS, // authoritative weekly Mystic Pond resource results
	NEW_HORIZONS_ASTROLOGY_PREVIEW = 948, // server-authored next Astrology Week result
	NEW_HORIZONS_HOUSE_OF_WISDOM, // deterministic per-town New Horizons scroll storefront stock
	NEW_HORIZONS_MUSTER = 951, // per-hero and per-dwelling weekly Recruitment Muster state
	NEW_HORIZONS_RANDOM_ARTIFACT_POOL = 959, // saved generated-random artifact pool exclusions
	NEW_HORIZONS_SPELL_POINTS, // Normal/Buffer pools, typed mutations, battle snapshots and Buffer rewards
	NEW_HORIZONS_METAMAGIC_REWARDS, // once-combat Spell Buffer use and sequence-closure rewards
	NEW_HORIZONS_MAGE_GUILD_SLOTS, // actual fixed-school visible counts and assigned schools
	NEW_HORIZONS_RELENTLESS_ASSAULT = 966, // per-side target streak and current activation snapshot
	NEW_HORIZONS_NO_QUARTER, // round retaliation block and next-activation morale penalty
	NEW_HORIZONS_SHIELD_MASTER, // exact Protect interception count, including Shield Master's second use
	NEW_HORIZONS_IRON_DISCIPLINE, // saved Hold the Line magical reduction snapshot
	NEW_HORIZONS_ADVENTURE_SPELL_UNLOCKS = 971, // persistent per-town Adventure Spell Guild unlocks
	NEW_HORIZONS_SIEGE_RATING, // timed Stronghold Ballista Yard Siege rating bonus
	NEW_HORIZONS_QUICKSAND, // player-selected canonical Quicksand action vectors
	NEW_HORIZONS_SHADOW_GIFT, // player-selected Shadow Gift sacrifice tier and battle health cap
	NEW_HORIZONS_PURIFY, // player-selected negative effect source groups carried by Purify actions
	NEW_HORIZONS_CRUSADE_MAGIC_REDUCTION, // timed fractional Magical Damage Reduction bonus type
	BATTLE_COMPLETED_HERO_SPELL_LEVELS = 978, // per-side accepted hero spell levels completed during battle
	NEW_HORIZONS_CREATURE_PROBABILITY_MODIFIERS, // timed final Luck ceiling and favorable creature proc multiplier
	NEW_HORIZONS_SHIELD_OF_CHAOS_PHYSICAL_REDUCTION, // timed fractional physical damage reduction bonus type
	BATTLE_HERO_MANA_EXPENDITURE = 982, // accepted hero spell and Counterspell costs spent during combat
	NEW_HORIZONS_SECOND_CHANCE = 985, // battle-long negative Luck suppression
	NEW_HORIZONS_GAMBLER, // round-long first attack Luck window
	NEW_HORIZONS_CHAIN_OF_FORTUNE, // pending different-stack Luck gift and round trigger limit
	NEW_HORIZONS_ADVERSE_COMBAT_REROLL, // side-owned once-per-battle adverse stochastic reroll
	NEW_HORIZONS_RALLY, // side-owned once-per-battle cancellation of a negative Morale trigger
	NEW_HORIZONS_RESERVE, // per-stack activation-scoped movement bonus after Waiting
	NEW_HORIZONS_CREATURE_ACTIVATION_DURATION, // generic bonus expiry when a creature's next activation begins
	NEW_HORIZONS_PHYSICAL_AFFLICTIONS, // effect-neutral physical-affliction identity and application order markers
	NEW_HORIZONS_LAND_SURVEYOR = 995, // per-hero weekly successful mine-capture allowance
	NEW_HORIZONS_OBSTACLE_MOVEMENT_COST, // spell-created terrain surcharge per newly entered hex
	NEW_HORIZONS_UNBREAKABLE = 998, // independent per-round negative Morale suppression
	BONUS_EFFECT_HOSTILITY, // target-relative enemy-applied bonus provenance
	NEW_HORIZONS_BLOOD_SCENT = 1002, // resolved attack-local low-health Bloodrage increment
	NEW_HORIZONS_MULTIPLE_ORDERS, // independent per-command Order snapshots and preservation-aware packets
	NEW_HORIZONS_DOUBLE_COMMAND, // immediate contextual Order continuation and combat usage
	NEW_HORIZONS_BATTLE_PLAN, // typed pre-combat Order opportunity before the first activation
	NEW_HORIZONS_INVESTOR_INCOME = 1008, // saved weekly per-hero Investor daily-income snapshots
	BATTLE_INITIAL_ARMY_VALUE, // captured raw starting army values and wandering-army classification
	NEW_HORIZONS_PORTAL_SOURCE = 1012, // linked external dwelling and weekly Portal choice, explicit recruitment context
	BATTLE_INITIAL_DEPLOYMENT_ORDER, // resolved first side for the ordinary initial deployment stage
	BATTLE_CASUALTY_PROVENANCE, // ordered usable casualty causes and temporary restoration identity in state updates
	NEW_HORIZONS_NECROMANCY_WIGHTS, // explicit Soul Harvester Wight output in post-battle summaries
	NEW_HORIZONS_NECROMANCY_SKELETON_FORM, // explicit upgraded Skeleton output in mixed Necromancy summaries
	NEW_HORIZONS_NECROMANCY_SPECIAL_CASUALTIES, // captured special corpse pools and weighted conversion summaries
	NEW_HORIZONS_NECROMANCY_OSSUARY, // authoritative town destination for redirected raised armies
	NEW_HORIZONS_NECROMANCY_LORD_OF_DEAD, // pre-conversion Bone Dragon result and defeated Champion snapshot
	NEW_HORIZONS_DIPLOMACY_ELIGIBILITY, // explicit map-authored neutral-join eligibility
	NEW_HORIZONS_DIPLOMACY_WEEKLY_STATE, // per-hero weekly Peacemaker and Tribute usage/protection state
	NEW_HORIZONS_RECRUITMENT_PACT_STATE, // per-hero active Recruitment Pact expiry day
	BONUS_SPELL_CASTER_OWNER, // stable spell-caster owner provenance for applied bonuses
	NEW_HORIZONS_PUPPET_MASTER_CONTROL, // one-activation action controller and fixed Lucidity markers
	BONUS_STATUS_TAGS, // explicit status classification and effect identity metadata
	NEW_HORIZONS_FORCED_MARCH, // daily exhaustion allowance and next-combat first-round Morale snapshot
	NEW_HORIZONS_CREATURE_ABILITY_SUPPRESSION, // typed timed capability restriction; legacy Forgetfulness remains unchanged
	NEW_HORIZONS_REWARDABLE_NEXT_LEVEL_EXPERIENCE, // percentage-of-next-level rewardable Experience
	NEW_HORIZONS_ELEMENTAL_SPELL_DAMAGE, // explicit element-subtyped final magical damage bonus
	NEW_HORIZONS_ELEMENTAL_REBIRTH = 1031, // frozen battle-start maximum aggregate HP basis for Rebirth
	NEW_HORIZONS_SACRED_COMMAND, // captured Sacred Command efficiency on issued Orders
	NEW_HORIZONS_KNIGHTLY_SEQUENCE, // captured Knightly Sequence efficiency on Orders
	NEW_HORIZONS_MANDATE_OF_HEAVEN, // Divine Mandate supports the Expert-perk fourth sequence
	NEW_HORIZONS_BATTLECRAFT_PREEMPTIVE_STRIKE, // per-stack first-melee reaction round marker
	NEW_HORIZONS_REBIRTH_OUTPUT_ORIGINAL_HP, // immutable initial aggregate HP on Elemental Rebirth output stacks
	NEW_HORIZONS_HERO_ACTION_SEQUENCE = 1038, // fixed recent ordinary Spell/Order action history for battle state
	NEW_HORIZONS_INCOMING_ELEMENTAL_SPELL_DAMAGE, // element-subtyped incoming spell damage modifier
	NEW_HORIZONS_SPELL_RESPONSE, // round-bounded response readiness from an accepted enemy hero spell
	NEW_HORIZONS_BATTLEFIELD_MASTERY, // per-round first eligible Wait/Defend award and per-stack provenance
	NEW_HORIZONS_ARMORER_LAST_STAND, // side-wide Last Stand use and activation-ending lethal retaliation state
	NEW_HORIZONS_PRIMARY_EXPERIENCE_REWARD, // explicit rewardable primary-XP classification
	COMPONENT_HELP_REASON, // optional localized reason appended to component help
	NEW_HORIZONS_CREATURE_TRANSIT_REACH, // static Pass-through and Long Reach creature capabilities
	NEW_HORIZONS_OVERWHELMING_FORMULA, // side-owned candidate cast tokens and first actual-damage winner
	NEW_HORIZONS_CONFUSION_STATE, // pending forced activation provenance and target resolved-behavior history
	NEW_HORIZONS_CONFUSION_MARKER, // source-bound pending Confusion marker and captured Confounder
	NEW_HORIZONS_PERFECT_FORTUNE, // captured Luck perk and independent first eligible physical strike token
	NEW_HORIZONS_ARMORER_DEFIANT, // hero-side historical round stamp for accepted non-magical retaliation denial
	NEW_HORIZONS_LUCK_SERENDIPITY, // previous-round positive Luck history and first-attack opportunity
	NEW_HORIZONS_LEARNING_MASTER_TEACHER, // fixed weekly Mentor recipient identities
	NEW_HORIZONS_OVERWATCH = 1054, // armed/consumed movement reaction provenance
	NEW_HORIZONS_PURSUIT_MARCH, // atomic Movement recovery and per-hero daily victory use
	NEW_HORIZONS_SAFE_BATTLE_FORMS, // JSON battle-form lifetime/pending protocol admission
	NEW_HORIZONS_REALITY_WARP_EXCHANGE, // atomic exact effect replacement and non-transferable metadata
	NEW_HORIZONS_FROZEN, // physical Freeze recipient history and Shatter feedback
	NEW_HORIZONS_PROSPECTOR = 1060, // independent per-hero weekly owned-mine visit receipt
	NEW_HORIZONS_SWIFT_REBIRTH, // reborn normal-activation priority and birth-round cap
	NEW_HORIZONS_MAGNATE, // owned-town visit history and seven-day income awards
	NEW_HORIZONS_VETERAN_COHESION = 1064, // once-combat personal Morale threshold receipt
	NEW_HORIZONS_HASTE_SPECIALTIES = 1066, // saved Haste specialty conversion admission
	NEW_HORIZONS_THANT_REANIMATE = 1068, // authored retained-specialty replacement admission
	NEW_HORIZONS_SAGE_GUILD_VISITS = 1070, // first Guild visits and globally revealed extra spells
	NEW_HORIZONS_FRAILTY_SPECIALTIES, // authored Frailty specialty replacement admission
	NEW_HORIZONS_AENAIN_FRAILTY_SPECIALTY, // captured Aenain replacement admission
	NEW_HORIZONS_PHOENIX_SPARK, // once-combat Champion rebirth receipt
	NEW_HORIZONS_RECRUITERS_CONTACTS, // hero weekly external dwelling refresh receipt
	NEW_HORIZONS_RECRUITMENT_TRAINING,
	NEW_HORIZONS_WAR_MACHINES_REPAIR,
	NEW_HORIZONS_CROSS_SCHOOL_FORMULA = 1078,
	NEW_HORIZONS_DEFENSIVE_START_SPECIALTIES = 1081,
	NEW_HORIZONS_OFFENSIVE_START_SPECIALTIES = 1083,
	NEW_HORIZONS_STARTING_DEVELOPMENT_PROFILES,
	NEW_HORIZONS_REMAINING_START_REPLACEMENTS = 1087,
	NEW_HORIZONS_CORONIUS_HOLY_WRATH,
	NEW_HORIZONS_FORCED_DISPLACEMENT, // explicit relocation cause for conditional physical immunities
	NEW_HORIZONS_PLAGUEBEARER, // captured Plague propagation limits and optional saved rules
	NEW_HORIZONS_RAPID_RESPONSE,
	NEW_HORIZONS_SEIZE_INITIATIVE = 1093,
	NEW_HORIZONS_DIPLOMACY_COHORTS,
	NEW_HORIZONS_CRISIS_COMMAND = 1097,
	NEW_HORIZONS_STARTING_BOOK_REPLACEMENTS, // captured exact default-only hero book table
	NEW_HORIZONS_REMAINING_SPELL_SPECIALTIES, // captured six spell successors and Phantom specialty identity
	NEW_HORIZONS_NAVIGATION_START_REPLACEMENTS, // captured Navigation successor profiles and exact native producer conversion
	NEW_HORIZONS_ARTIFACT_MANA_REGENERATION, // captured optional exact Mana artifact regeneration tiers
	NEW_HORIZONS_GLYPHS_OF_FEAR_AURA, // captured optional query-only Fortress aura
	NEW_HORIZONS_LIGHTHOUSE_DEPARTURE, // captured owned Castle departure policy and movement receipt
	NEW_HORIZONS_WATER_WALK_DAY_END, // captured same-day legal-land reserve enforcement
	NEW_HORIZONS_PROTECTED_ADVENTURE_BARRIERS, // authored barriers and accepted flight source layer
	NEW_HORIZONS_IMPLOSION = 1107, // captured canonical Implosion, Teleport and Dispel clauses
	NEW_HORIZONS_FINAL_LUCK, // captured final direct physical Luck multiplier
	NEW_HORIZONS_MORALE_EXTRA_DAMAGE, // captured Morale extra-activation direct attack damage and provenance
	NEW_HORIZONS_COMBAT_ACTIVATION_SNAPSHOT = 1111, // binary No Quarter lifetime and Veteran physical damage history
	NEW_HORIZONS_HERO_LUCK, // accepted Hero Luck/Morale receipts, streams and Order allowances
	NEW_HORIZONS_WEIGHTED_PERKS_AND_DRUID_SPECIALTIES, // captured weighted offers and authored Druid specialty policies
	NEW_HORIZONS_FORTUNE_CHILD_AND_ARCANE_PREPARATION, // captured Daremyth Luck and Serena temporary combat Buffer

	NEW_HORIZONS_BOTTOMLESS_MIND,

	NEW_HORIZONS_MASTER_SPELLWARD,
	NEW_HORIZONS_R2_PERK_OFFERS, // captured parent-first normalization and same-tier selection policy
	NEW_HORIZONS_STRICT_PERK_PROGRESSION, // independently captured next-tier and distinct offered-parent policy
	NEW_HORIZONS_FLY_DAY_END, // optional captured same-day ordinary landing reserve for Fly

	NEW_HORIZONS_INDIVIDUAL_SPECIALTY_RIDERS, // captured Isra and Malekith individual coefficients

	NEW_HORIZONS_SCHOOL_SPELLCRAFT_SPECIALTIES, // optional captured school-scoped Spellcraft riders

	NEW_HORIZONS_ADDITIONAL_SPECIALTIES, // optional captured additional individual specialty policies

	NEW_HORIZONS_REPLAY_PAYLOAD_VERSIONS, // exact snapshot and per-packet replay encoding provenance

	NEW_HORIZONS_RECOVERY_SPECIALTIES, // captured recovery riders and accepted-combat day provenance
	NEW_HORIZONS_REMAINING_SPECIALTY_RIDERS, // independently optional remaining specialty families
	NEW_HORIZONS_REVISED_ORDERS, // captured Feint/Vanguard profile and nominal snapshots

	NEW_HORIZONS_SKELETON_NECROMANCY, // captured Skeleton-focused Necromancy perk policy

	NEW_HORIZONS_NECROMANCY_POLICY_V2, // captured revised Necromancy passives and yield policy

	NEW_HORIZONS_SORCERY_REVISION, // timed summon state and all-magical incoming vulnerability

	NEW_HORIZONS_NEUTRAL_ARMY_SIZE, // captured initial and natural-regeneration army-size trial

	NEW_HORIZONS_MANA_LEECHES, // optional captured Ignatius attack theft policy
	NEW_HORIZONS_SERPENTS_EMBRACE, // captured Fafner source-activation restraint

	NEW_HORIZONS_GHOST_UPGRADE, // captured Vidomina Wraith-to-Ghost upgrade identity
	NEW_HORIZONS_RECRUITMENT_GROWTH, // captured final recruitment growth percentage
	NEW_HORIZONS_PARALYZING_GAZE, // captured Ajit pending normal-retaliation cancellation
	NEW_HORIZONS_FOREST_AMBUSH = 1136, // captured Ivor nonmagical Wait/first-shot rules
	NEW_HORIZONS_PETRIFYING_BLOOD = 1137, // captured Bron identity and per-stack round receipt

	NEW_HORIZONS_LIVING_INFERNO = 1138, // captured Fiur burning movement trail
	NEW_HORIZONS_AERIAL_SUPREMACY = 1139, // captured Edric aerial counters, round-use and typed strike excursion

	NEW_HORIZONS_DREAD_CAVALRY = 1140, // captured Tamika continuation/state, after real Edric1139

	NEW_HORIZONS_BANK_CREATURE_REMAINDER = 1141, // unclaimed bank troops are loot, not renewed guards
	NEW_HORIZONS_GENIE_SAGE = 1142, // captured Iona Wishes options and Thane earned-level growth
	NEW_HORIZONS_SYLVAN_TACTICS = 1143, // captured faction policy and bounded combat history

	NEW_HORIZONS_ORDINARY_CREATURE_SPECIALTIES = 1144, // captured first six ordinary creature identities

	NEW_HORIZONS_ADJACENCY_FILTERS = 1145, // generic static adjacency metadata; preserve all first-six1144 layouts

	NEW_HORIZONS_ORDINARY_CREATURE_POLICY_EXTENSIONS = 1146, // captured Pasis/Korbac/Tyraxor/Kalt policy keys
	NEW_HORIZONS_ORDINARY_RANGED_SPECIALTIES = 1148, // captured Jabarkas and Christian policies
	NEW_HORIZONS_ORDINARY_MAINTENANCE_SPECIALTIES = 1149, // captured Josephine, Gerwulf and Krellion policies
	NEW_HORIZONS_ORDINARY_MACHINE_SPECIALTIES = 1150, // captured Torosar and Gurnisson policies
	NEW_HORIZONS_ORDINARY_COMBAT_SPECIALTIES = 1151, // captured Sorsha, Straker, Yog and Ufretin policies and reserved melee effects
	NEW_HORIZONS_LEADERSHIP_NEUTRAL_CALIBRATION = 1152, // reserved resolved neutral-generation policy
	NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES = 1153, // reserved combined successor; admit each module separately
	NEW_HORIZONS_OPTIONAL_QUICK_STUDY = 1154, // reserved optional level-up reroll envelope
	NEW_HORIZONS_PASSIVE_FACTION_SKILLS = 1155, // proposed combined new faction-skill capture/state epoch

	NEW_HORIZONS_FACTION_SKILL_REVISIONS = 1156, // round-point Metamagic and revised faction perks

	NEW_HORIZONS_NATIVE_RULES_REDESIGN = 1157, // finite Command, elemental Attunement and Magic Arrow profiles
	NEW_HORIZONS_COMMAND_AUTHORITY = 1158, // army Command receipts, Authority and passive Warfare; new games only
	NEW_HORIZONS_LEADERSHIP_EFFICIENCY = 1159, // unrestricted armies, captured Leadership efficiency and unified rank/perk progression
	NEW_HORIZONS_FOUR_OFFER_PROGRESSION = 1160, // fixed weighted Skill/perk groups, one advancement per level
	NEW_HORIZONS_ESTATES = 1161, // kingdom recruitment ledger, steward assignments and defended mine provenance

	RELEASE_170 = HOTA_MAP_STACK_COUNT,

	NEW_HORIZONS_SORCERY_RETIREMENT = 1162, // incompatible retired spell/state removal
	NEW_HORIZONS_SHARED_CAPTURED_RULES = 1163, // immutable world-local captured rules table
	NEW_HORIZONS_CONSECRATED_ARMS = 1164, // prayer/shield state and replacement faction perk identities
	NEW_HORIZONS_DOUBLE_CAST_CHOSEN_PRAYERS = 1165, // Double Cast offer/use state and chosen prayer action fields
	NEW_HORIZONS_REVISED_SPECIALTIES = 1166, // captured revised specialties, core Stewardship and Precise Casting policy
	NEW_HORIZONS_SYLVAN_AMBUSH = 1167, // Sylvan Tactics policy 5 captures and per-unit Ambush battle state
	NEW_HORIZONS_WARCAST = 1168, // Warcasting Skill roster captures and warcast Order snapshots
	NEW_HORIZONS_MARCH_LEFT = 1169, // per-stack Day's March (march left) and the movement-limit flag
	NEW_HORIZONS_DUNGEON_SPECIALTIES = 1171, // Running Start snapshot and Dungeon specialty combat receipts
	NEW_HORIZONS_NECROPOLIS_SPECIALTIES = 1170, // Residual Life and Eternal Servitude provenance
	NEW_HORIZONS_STRONGHOLD_SPECIALTIES = 1172, // Staffbreaker and Stronghold specialty state
	NEW_HORIZONS_FORTRESS_SPECIALTIES = 1173, // captured Fortress specialties and varied Poison/Cripple status policy

	NEW_HORIZONS_CONFLUX_SPECIALTIES = 1174, // ranged chain origins and Conflux specialty state
	NEW_HORIZONS_ACTIVATION_INPUT_READY = 1176, // activation preparation and input readiness
	NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT = 1177, // captured local shops, passive carts, faction Tent riders and spell-group chronology
	NEW_HORIZONS_CART_STORES = 1178, // per-instance Ammo Cart Stores
	NEW_HORIZONS_QUARTERMASTER = 1179, // Quartermaster Skill roster captures, Supply and Ballista/Cart perk receipts
	NEW_HORIZONS_BATTLE_STALEMATE = 1180, // battle stalemate round-limit window
	NEW_HORIZONS_CARAVANS = 1181, // provisional until final Beta 13 rebase
	NEW_HORIZONS_GOVERNOR_RESEARCH = 1182, // local Governor research preview on Beta 13
	NEW_HORIZONS_GOVERNORS = 1183, // persistent Governor jurisdictions and administration
	NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS = 1184, // five-rank programs, regional tracks and targeted land use
	NEW_HORIZONS_FIRST_TAVERN_HIRE = 1185, // per-player first paid Tavern hire availability
	NEW_HORIZONS_TOWN_SPECIALIZATIONS = 1186, // intrinsic town specialty and development-based Governor experience
	NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES = 1187, // Cistern Buffer rule and Foundry receipts
	NEW_HORIZONS_LEADERSHIP_BYPASS = 1188, // saved match-wide Leadership efficiency cheat
	NEW_HORIZONS_LEADERSHIP_MODES = 1189, // No/Soft/Hard Leadership match policy and its new-game request
	NEW_HORIZONS_GOVERNORS_OPTION = 1190, // new-game Governors on/off request
	NEW_HORIZONS_DAYS_MARCH_OPTION = 1191, // match-wide Day's March on/off and its new-game request
	NEW_HORIZONS_CARAVANS_OPTION = 1192, // new-game Caravans on/off request
	NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION = 1193, // seven new Governor projects, weekly allowance receipts, growth Fishery
	NEW_HORIZONS_SECRET_TUNNEL = 1194, // town building bonuses rebuilt once: Secret Tunnel sorties replace its retreat
	NEW_HORIZONS_ELEMENTAL_NEXUS = 1195, // Conflux Elemental Nexus mode per town and its change packets
	NEW_HORIZONS_SUPPORT_MACHINE_MARKERS = 1196, // Cart and Tent hit markers, revised Quartermaster perks, Stores retired
	NEW_HORIZONS_GOVERNOR_ONLY_STEWARDS = 1197, // captured Estates policy 3 (governor-only stewards), Grave Profiteer and Town Development specializations
	NEW_HORIZONS_STANDING_CART_EFFECTS = 1198, // standing Cart effects: Reliquary souls, Capacitor shred; old Cart receipts dropped
	NEW_HORIZONS_HOUSE_OF_WISDOM_REFRESH = 1199, // month of each town's last House of Wisdom refresh
	NEW_HORIZONS_GOVERNOR_FACTION_PROGRAMS = 1200, // eleven faction programs, War Seminars receipts, retired caravan-era projects
	NEW_HORIZONS_TENT_ACTIONS = 1201, // faction Tent actions: the Yurt tonic replaces the seven retired Tent riders
	NEW_HORIZONS_ELEMENTAL_TIDES = 1202, // Elemental Attunement policy 2 (Elemental Tides) captures
	NEW_HORIZONS_ON_HIT_CART_EFFECTS = 1203, // Hellforge burning-hex ignition state per unit
	NEW_HORIZONS_TOWN_NAME_SPECIALIZATIONS = 1204, // Heroes V town-name specializations, 11 effect types, weekly visit week
	NEW_HORIZONS_REINFORCED_MACHINES = 1205, // support-machine policy 2 and Sylvan Tactics policy 6 captures, Fleetfoot wait activation
	NEW_HORIZONS_RESISTANCE = 1206, // RESISTANCE and RESISTANCE_PENETRATION bonus types, damage kind on BattleStackAttacked
	NEW_HORIZONS_MAGIC_SHOT_AND_GROUNDING = 1207, // MAGIC_SHOT and SPELL_GROUNDING bonus types
	NEW_HORIZONS_CLEAVE_STATE = 1208, // per-unit Cleave use of the current activation in binary stack descriptors
	NEW_HORIZONS_RESISTANCE_RULES = 1209, // Resistance rules live in shipped content; earlier saves are refused
	NEW_HORIZONS_UNIFIED_ACTIVATION = 1210, // Holding stance distinct from basic Defend, and moved-this-activation state
	NEW_HORIZONS_OPPORTUNITY_ATTACK = 1211, // per-round Attacks of Opportunity counter on battle stacks
	NEW_HORIZONS_HAZARDOUS_BEASTS = 1212, // Hazardous Beasts captures, BEAST_ABILITY and IGNORES_OPPORTUNITY_ATTACKS, beast unit state
	NEW_HORIZONS_INSPECTED_NEUTRAL_ARMIES = 1213, // players who saw a neutral army's exact numbers before a fight
	NEW_HORIZONS_PENDING_HERO_CHOICES = 1214, // level-up choices wait on the hero, also with the battle's held answer
	NEW_HORIZONS_ITEM_MOVEMENT = 1215, // the Movement that worn items gave a hero this morning
	NEW_HORIZONS_OUTFITS = 1216, // the items a hero wore at dawn, the hero whom an item serves today, and the two outfits
	NEW_HORIZONS_ITEM_EFFECTS = 1217, // the bonus types of the 0.97 artifacts, and new daily amounts of the resource carts
	NEW_HORIZONS_REMEMBERED_OBJECTS = 1218, // what each team remembers of objects out of its sight
	NEW_HORIZONS_WEEKLY_STRUCTURES = 1219, // flags on Windmills, Water Wheels and Mystical Gardens, and what each paid this week
	NEW_HORIZONS_HERO_SIGHTINGS = 1220, // where each team last saw the rival heroes that are out of its sight
	NEW_HORIZONS_TOURNAMENT = 1221, // the Tournament mode request, its schedule and score, and the tournament fight mark of a battle
	NEW_HORIZONS_MERCHANT_RESERVATIONS = 1222, // the slot that a town Artifact Merchant keeps this week for a combination artifact
	NEW_HORIZONS_DIFFICULTY_CHOICES = 1223, // starting resources apart from the chess piece
	NEW_HORIZONS_SEALED_LANDS = 1224, // the random map option without contact between the sides
	NEW_HORIZONS_TOURNAMENT_RETURN = 1225, // whether a tournament hero beaten by neutral troops returns to a town
	NEW_HORIZONS_SMALL_ATTRIBUTES = 1226, // small hero attributes and the hero seed of the match, no saved Battle-Tested award; earlier saves are refused
	NEW_HORIZONS_STANCES = 1227, // the stance of each side of a battle and the opening stance of a hero, with ruleset 5 of the Orders; earlier saves are refused
	NEW_HORIZONS_CHAMPION_CLASSES = 1228, // the champion class of a hero and the source of its bonuses; earlier saves are refused
	NEW_HORIZONS_MAP_RICHNESS = 1229, // how rich the player wants a random map to be: mines, dwellings and the like
	MINIMAL = NEW_HORIZONS_CHAMPION_CLASSES,
	CURRENT = NEW_HORIZONS_MAP_RICHNESS,
};

inline bool isSupportedNewHorizonsVersion(ESerializationVersion version)
{
	return version >= ESerializationVersion::MINIMAL && version <= ESerializationVersion::CURRENT;
}
