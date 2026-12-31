# New Horizons content development

## Authority and source map

Gameplay follows the [private game-design canon](https://github.com/thegandalf196/new-horizons-docs/blob/main/canon/game-design.md) and only
accepted amendments. The [amendment boundary](../NEW_HORIZONS_PENDING_CHANGES.md)
retains public compatibility contracts, not new design proposals; use the
private design library's `proposals/` and accepted-decision process.
The current phase is stabilization/integration. Governors/Castellans and Caravans
are deferred; Doctrine is retired. Provisional coefficients are tunable, not final
balance. Never turn obsolete summaries, artwork or saved legacy profiles into
current default rules.

`config/newHorizonsPerks.json` is the manually maintained runtime Skill/perk catalogue;
`config/newHorizonsHeroes.json` supplies captured Hero policies;
`Mods/new-horizons/Content/config/` contains curated entity overrides.
Use `tools/update-new-horizons-module.py` and its focused tests rather than
hand-editing generated metadata. Confirm actual tool options before invocation.
Canonical source identity and regeneration consistency are content gates, not
gameplay certification.

### Leadership efficiency and generated metadata

Capability rules v7 capture the Leadership profiles, creature Requirements and
`leadership.efficiencyPolicy` Authority percentages. Fresh rules contain no
`armyCommand`; `defaultStartingArmyVersion` independently preserves the accepted
Castle default package. Stable `new-horizons:discipline` is Discipline,
`new-horizons:command` is Warfare, and `new-horizons:authority` specializes
Leadership. Do not rename historical IDs or reinterpret old captures. The
[new-game-only boundary](Serialization.md#current-save-boundary) retains 1159 as
the oldest supported format; newer advancement and Estates captures require
their own successor feature versions. Older Command awards are never converted
into Leadership or creature bonuses.

Edit authored registries and texts directly. No private design document is read
by public builds or source tests. The existing module generator refreshes module
settings/translations, registered Skill entities and metadata from those public
inputs; it does not generate a new design or rewrite native consumers. With
`NH_PYTHON` set to a verified absolute interpreter, run:

```sh
"$NH_PYTHON" -B tools/update-new-horizons-module.py
"$NH_PYTHON" -B tools/update-new-horizons-module.py --check
```

Use its explicit `--refresh-authority-weights` authoring mode only when updating
Authority weights from the existing primary growth vectors; `--check` verifies
the derivation without writing. The other existing manual generators are
`tools/update-new-horizons-categories.py` and
`tools/update-new-horizons-convenience.py`; inspect their options for their own
outputs. They do not migrate saved armies or synchronize every localized string.

The independent neutral-army and recruitment-growth settings, including initial
recruitment supply, use the [army generation runtime contract](NewHorizonsNeutralArmies.md).
Regenerate module metadata after changing authored captures; a generated copy must
agree with its registry rather than silently overriding it with stale settings.

### Current advancement and Estates captures

`fourOfferProgressionVersion: 1` selects four fixed weighted groups and one
advancement per ordinary level-up. Parent Skill identities are captured with the
offer; perk alternatives come from the full live eligible pool for that parent.
The offer waits on the hero until it is answered; see
[pending hero choices](Serialization.md#pending-hero-choices).
Draws use raw captured class weights. An externally learned zero-weight Skill
uses weight1 only for perk-parent selection. Rank and perk prerequisites remain
separate, accessible earlier tiers may supply additional distinct perks, and the
maximum remains three perks per Skill. External Skill teaching grants no automatic
perk. Fresh authored starts retain their separate initialization contract.

Do not attach the new marker to an old pending transaction. Historical
`unifiedSkillProgressionVersion: 1` retains rank-plus-perk completion; the two
markers are mutually exclusive. `NEW_HORIZONS_FOUR_OFFER_PROGRESSION` (1160)
protects the new captured choices and pending state. Unsupported writes reject
them before enclosing prefixes. UI and AI use the same live acquisition checks.

`estatesPolicyVersion: 1` selects the revised ten-perk Estates catalogue and its
economy hooks. Marker absence retains the complete historical catalogue, selected
IDs and runtime meanings, including Advanced Mercenary Company. Source defaults
replace retired starting choices explicitly; saved selections are not renamed.
`NEW_HORIZONS_ESTATES` (1161) protects the new policy and transaction state.
Resource rewards, production, market counts, recruitment and construction use
shared quotes or eligibility rules for previews and authoritative commits.
`estatesPolicyVersion: 2` keeps that catalogue and makes stewardship a core
rule: any owned map hero may steward one owned town for 500 Gold daily, or 1,000
with the Stewardship perk. Policy 1 saves keep perk-only stewards at 1,000 Gold.
`estatesPolicyVersion: 3` (format 1197) marks the Town Development package:
with the match option (`TOWNS_GOVERNORS`, shown as Town Development) on, the
governor appointment is the steward assignment; with it off there are no
assignments, appointment UI, reminder or AI pass, and no intrinsic town
specialization is active (`newHorizonsEstates::townDevelopmentPackageOff`). Its Stewardship perk adds one
nonstacking 20% (rounded down) to each Hall's Gold for the match before the
income handicap (`stewardshipHallGold`), shown as a separate Stewardship income
line; the governor still earns 1,000 instead of 500. Policy 2 saves keep core
stewards, except beta matches started with an explicit Governors-off request,
which also count as Town Development off.
The shared eligibility and income helpers live in `lib/mapObjects/EstatesStewardship`.

`spellcraftPolicyVersion: 2` makes Precise Casting halve the target's resistance
chance. Without the marker, saves keep the historical friendly area-centre
protection.

`revisedSpecialties` in the hero rules captures specialties revised on
2026-11-20, one child row per hero. Absence keeps every historical specialty;
`lib/entities/hero/NewHorizonsRevisedSpecialties` owns validation, effects and
presentation. The Castle combat rows (`volleyCommand`, `aerialSupremacy`,
`benedictionOfArms`, `pariah`, `frostMantle`, `quickStudy`, `sermon`) are parsed
by `NewHorizonsCastleSpecialties`; each present row retires that hero's historical
specialty. Clavius's `graveProfiteer` row (format 1197) replaces `lordOfTheCrypts`
in new captures: after each battle his owner gains `goldPercent` plus
`goldPercentPerLevel` per hero level, up to `maximumGoldPercent`, of the ordinary
recruit Gold cost of the creatures his Necromancy added to his own army, rounded
down (`server/battles/NewHorizonsNecromancyDelivery.cpp`). As in the level rule, the authored base is the hero level 1 value and
grows by `perLevel` per further level, within its cap. Frost Mantle's cloak runs the `new-horizons:frostMantle`
combat event; Quick Study derives seen spells and spent copies from each side's
saved completed hero-cast history, so neither adds battle-state fields.
The Castle adventure-map rows (`forcedMarch` for Sylvia, `wellConnected` for Lord
Haart, `almsOfTheFaithful` for Caitlin) live in
`lib/entities/hero/NewHorizonsCastleAdventureSpecialties`; a captured row retires that
hero's historical specialty bonuses and skill-specialty marker. Sylvia's next-combat
Morale penalty is an ordinary `ONE_BATTLE` hero bonus, so it is saved with the hero.
Haart's discount is part of the shared recruitment quote
(`lib/mapObjects/EstatesRecruitmentQuote`) that prices, affordability, AI baskets and
payment all use; it never advances the Conscription ledger. Caitlin's treasure-chest
donation (`lib/rewardable/NewHorizonsChestDonation`) is paid before the chest Experience,
from the declined Gold option after Tax Collector.
The Rampart rows (`useTheGround`, `elusive`, `patroness`, `giantSlayer`, `livingRemedy`,
`sorceressOfEnroth`, `brittle`, `againstTheOdds`, `perfectMount`, `treantmoot`,
`forestAmbush`) are parsed by `lib/entities/hero/NewHorizonsRampartSpecialties`. The
New and Replaced rows retire that hero's historical specialty; `perfectMount`,
`treantmoot` and `forestAmbush` revise or scale the existing one. Combat rules shared
by the authority, the client and the battle AI live in
`lib/battle/NewHorizonsRampartSpecialties` (damage factors, Brittle and Living Remedy
bonuses, Gem's free first spell in the battle spell cost); the server applies the cast
riders and Melodia's battle-start Luck in `server/battles/BattleRampartSpecialtyCasts`.
Kyrre's Elusive is one check, `lib/pathfinder/NewHorizonsElusive`, used by the per-hero
guard query and the server movement guard check, so the adventure AI inherits it.
Jenova's weekly collection is marked with an ordinary `ONE_WEEK` hero bonus per town,
so no state is added to the save format.
The Academy rows (`hardened`, `spoilsOfAlchemy`, `spellSculptor`,
`wellspringOfWealth`, `stormLord`, `serpentsEmbraceBound`, `goldStandardDiscount`,
`inexhaustibleKnowledge`, `halonNullifyingShot`, `focusMagicSpecialty`, `sageOfTheAges`) are parsed by
`lib/entities/hero/NewHorizonsAcademySpecialties`. The New and Replaced rows (Neela,
Rissa, Astral, Aine, Solmyr, Theodorus) retire that hero's historical specialty;
`halonNullifyingShot` moves Theodorus's Nullifying Shot to Halon and retires Halon's
flat extra Double Cast use; the stashed `spellweaver` row and Astral's `practiceMakesPerfect`
are retired content (listed in `isRetiredRevisedSpecialtyRow` and on the wiki Graveyard page):
they still load from a capture but are never shipped; the others revise
the existing one, and a capture without `sageOfTheAges` keeps Thane's +1/+1. Neela's
Hardened mark and Fafner's bound-target bonus are combat rules in
`lib/battle/NewHorizonsAcademySpecialties`; the server applies Hardened marks, Astral's
practice, Theodorus's round-start Mana and Rissa's Mercury in
`server/battles/BattleAcademySpecialties`. Storm Lord and
Practice Makes Perfect scale the Spell Power term through the Spellcraft cast context.
Astral's per-spell practice is an ordinary permanent hero bonus set by the
`SetNewHorizonsSpellPractice` packet, so no state is added to the save format.
Astral's Spell Sculptor (`spellSculptor`, a level-scaled percent) drives the retired
Metamagic v2 overkill spill and friendly-damage retention through the same helpers:
`lib/spells/NewHorizonsMetamagicOverflow` (live cast, hover preview and the battle AI's
native projection) and `newHorizonsMetamagic::friendlyDamagePercent`. The value derives
from his level, so nothing is saved. His Magic Arrow start is starting-book revision 8.
The Sorcery perk Twin Arrow is the bonus `SPELL_SECOND_TARGET` in the perk data. Its hit and
the spill land through `lib/spells/SecondarySpellHits` after the cast has resolved, first the
second arrow and then the spill, so neither counts as a cast. A spell with
`ignoresMagicResistance` (Magic Arrow) ignores it for its own hits and the second arrow; the
spill meets it (`resistance::magicHitForSpill`). `creatureDirectDamage` in a spell's row of
`config/newHorizonsMagic.json` replaces `directDamage` for casters that are not heroes; Magic Arrow
uses it, so Faerie Dragons deal 20 damage and 1 more for each point of their spell power.
The `costs` in `config/newHorizonsMagic.json` are the written Mana costs. `listedCostPercent`
scales those of combat spells, rounded up, before Wisdom and every other modifier; displays, the
server and the AI all read the scaled number. `listedCostAppliesToAdventureSpells` extends it to
adventure spells, the Boots of Levitation and the Angel Wings. Rules without `listedCostPercent`
keep the written costs.
`spellDamageBonusesCombine` says how a hero's bonuses to spell damage combine
(`lib/spells/SpellDamageBonuses.h`). With `add` all percentages are added up: a bonus to the Spell
Power part counts for that part, a bonus to the whole damage for the listed damage. With `multiply`,
and in rules without the setting, each multiplies the result of the one before. What the target does
to the damage, Hero Luck, healing and the spells of creatures multiply in both.
Solmyr's Lightning Bolt start is the 25th `startingBookReplacements` row; the 24-row
(Castle) and 22-row tables of earlier captures stay valid.

Lady Hortenilla keeps the `core:sirMullich` identifier and portrait index 144. Her name, texts and
specialty come from `Mods/new-horizons/Content/config/heroes/hortenilla.json`; loading an older save
replaces the former fixed Speed bonus with the present rows (`ArmySpeedSpecialty.h`).

Elandris keeps the `core:gelare` identifier; his name comes from
`Mods/new-horizons/Content/config/heroes/elandris.json`. His Connoisseur of Ancient Tomes
(`ancientTomes`: `min(maximumPercent, basePercent + percentPerLevel x level)`, at most 90)
applies only through `newHorizonsHouseOfWisdom::scrollQuote`, which the storefront, the
server purchase and Nullkiller2 share. The buyer pays the cheaper of his price and the
Estates quote, so it never stacks with Hoarder, and no scroll is discounted by more than 90%.
Gelare's `wiseBenefactor` row is retired content. The icon stem `ElandrisAncientTomes`
(NHART, `assets/new-horizons/elandris-ancient-tomes-specialty-selection.json`) is registered in
`NewHorizonsSpecialtyArtwork.h`; the hero window shows the stock frame for any registered stem
the pack lacks. Every House of Wisdom draws a new six-scroll stock on the first day of each
calendar month (`CGTownInstance::refreshHouseOfWisdomScrolls`, server only) and records that
month, so no month refreshes twice.

### Historical perk-offer policy2

For historical advancement, `offerWeightPolicyVersion: 2` selects the compressed
parent-first lottery. The four-offer profile uses raw class weights instead,
even though it retains this marker for the older captured policy infrastructure.
`perkOfferNormalization.maximumPreferenceRatio` is a finite value at least1
(default2); `mathVersion: 1` identifies its saved numerical policy. Reuse the
complete captured class Skill row, including positive unlearned/capped Skills,
to determine normalization bounds. Do not derive bounds from eligible parents.
The implementation uses software-decimal normalization and a common2^32
integer quantum, followed by integer sampling from the local seeded generator.
This is a quantized distribution, not a claim of exact real arithmetic or of
unperformed cross-platform certification. Keep the transaction-local normalized
row reusable when a pending query is reopened, but reevaluate eligibility live.

Historical parent selection and uniform perk selection are separate. Captured
`unifiedSkillProgressionVersion: 1` additionally requires strict progression and
weight policy2: each acquired Skill rank immediately queues its full eligible
tier pool. `maxPerkChoices: 2` limits the historical random sampler, not that
mandatory pool. Level-ups, external grants and starting heroes resolve missing
tiers in order; the simulation preserves pending offers across interruption and
save/load. Reuse shared acquisition validation in UI and AI consumers. Current
rank-plus-perk progression never samples a separate perk parent or offers a
perk-only level-up. These rules do not describe the new four-offer profile.

The progression marker is separate from weighting policy2 and the mathematical
ratio `R`. Marker absence preserves historical policy2 duplicate-tier selections,
its two-distinct-perk sole-parent fallback, and its existing captured queries.
Policy1 and absent-weighting-policy worlds retain their earlier behavior.
Never add the strict marker to an old world or normalize an invalid strict save
by dropping selections. `NEW_HORIZONS_STRICT_PERK_PROGRESSION` (1118) protects
strict captures; older formats must refuse them rather than omit the rule.
Zero-weight learned exceptions retain minimum parent weight and all existing
acquisition restrictions. Test offers, query replies and serialization together.

Principal consumers are entity handlers/bonus rules in `lib/`, validated
execution in `server/`, detached projections and target valuation in
`AI/BattleAI/`, adventure decisions in `AI/Nullkiller2/`, and presentation in
`client/`. UI submits requests rather than mutating authoritative state.
New config admission must reject malformed input through the real loader/schema,
with explicit old-save compatibility and unsupported-format behavior.

## Captured identities and effects

Fresh default Hero starts, map-prescribed starts and captured historical heroes
are distinct contexts. Specialty graphics/descriptions must follow the actually
resolved policy/effect, not overwrite legacy captures with a new default image.
Creature-line specialties follow their real target identity, including historical
internal naming such as Stone Golem's `core:ironGolem`.
Do not invent absent level scaling, Masterful variants or extra riders from an
art brief. Configuration, bonus producer and resolved presentation must agree.

The current perk catalogue preserves saved identities when effects are revised:
`offense.encirclement` is displayed as Spearhead, `armorer.shieldMaster` remains
Shield Master, `command.combinedArms` remains Combined Arms, and
`lightMagic.crusader` is displayed as Exalted Champion (all in `new-horizons:`).
Resolve names and effects from the captured rules context for historical heroes;
never relabel or reinterpret saved historical perks with current defaults.

The Chosen has its own `new-horizons:theChosen` spell identity. Current magic
configuration keeps historical Crusade inactive rather than reusing its ID.
The Chosen is a level-5 Light spell costing 39 Mana, granting native additional
attack, unlimited retaliations, flight and jousting to one eligible recipient
per original army. Its captured profile supplies a nominal 2–4-round duration;
with Expert Light's coefficient, raw Spell Power 6 and 12 reach 3 and 4 rounds.
Apply Exalted Champion's extra round after the nominal cap, alongside the
established duration extensions. Validate replacement, immunity, stasis and
Reality Warp against the one-recipient invariant, including dead stacks.
These are content/runtime contracts; source checks do not establish gameplay
acceptance.

Normal Spell Points and Buffer are separate pools, spent Buffer first. Capacity
changes are event-driven complete equipment/bonus transactions, not render/movement
polling; capacity growth does not refill Normal or alter Buffer. Inscribed eligible
combat spells do not require School proficiency to cast; acquisition gates remain.
Hat access is temporary without erasing independent learning. See
[Spell Point migration](../NEW_HORIZONS_SPELL_POINTS.md).

Where a captured spell roster applies, admit IDs before definition, school, icon
or castability lookup. Use one captured presentation context for filtering, counts,
tabs, sorting and paging; show-all bypasses possession, not roster admission.
Missing battle context must not fall back to the current world. Navigation follows
available saved schools, with stale selection returning to All and a valid page.
Keep excluded stored quick-slot preferences reserved and noncastable rather than
erasing or autofilling them; write canonical scoped keys only after valid explicit
selection. These contracts do not activate an inactive roster policy.

Use `SpellSchool::serializationKey()` when comparing module-qualified school identity; a bare `encode()` key cannot distinguish curated schools from third-party schools with the same local name. Preserve the supported legacy numeric decoding path separately.

Creature-category presentation comes from the actual stack's saved battle context
or its actual world callback, captured before a preview node is fabricated. Never
infer a category from legacy tier, upgrade graph or installed defaults; an absent
battle view does not fall through to world data. Recapture and clear optional
widgets when their subject changes, including commander rebuild paths.

### Quicksand Spell Power units

New Quicksand rows capture `rawSpellPowerPerPatch: 3`: ordinary patch count is
`min(5, 2 + floor(scaled displayed Spell Power / 3))`. School, Spellcraft and
eligible cast modifiers strengthen only the power term; Mire Shaper adds its
patch after the ordinary cap. The field is a positive integer exclusive to the
Quicksand row in magic rules version 3.

An absent field preserves the earlier count denominator of `60 × caster power
divisor`; a historical hero with divisor 10 therefore retains unmodified thresholds
600/1200/1800. Never add the field to a loaded historical profile or rewrite its
other captured values. Count generation and descriptions share the same unit
selection. The existing JSON representation retains the optional field without a
new binary state layout. Synthetic tests projecting current data into v1/v2 must
remove the v3-only field, rather than widening historical schemas.

## Focused verification

Use the narrow fixtures corresponding to the changed consumer, then the relevant
compound interaction. Useful maintained entry points include:

- `tools/tests/test_new_horizons_perk_data.py`,
  `test_new_horizons_content.py` and `test_new_horizons_hero_data.py`:
  source/catalogue/entity consistency.
- `test/hero/NewHorizonsHeroRulesTest.cpp`,
  `NewHorizonsPrimaryGrowthTest.cpp`, `NewHorizonsPerkRulesTest.cpp` and
  `NewHorizonsCommandRulesTest.cpp`, `NewHorizonsCommandStateTest.cpp` and
  `NewHorizonsCommandPlacementTest.cpp`: historical captures and unrestricted slot admission.
- `test/server/battles/NewHorizonsCommandTest.cpp`,
  `NewHorizonsDemonicGatingTest.cpp`, `NewHorizonsPlagueTest.cpp` and
  `NewHorizonsSpellLockControlTest.cpp`: real validated battle transitions.
- `test/battleAI/NewHorizonsGenieSupportAITest.cpp`: shared creature casts,
  target-pool legality, deterministic forecasting and actual AI requests.
- `test/nullkiller2/` and `NH_AI_EXCHANGES.md`: adventure planning, physical
  army conservation and unrestricted seven-slot admission.

A detached forecast must not consume live RNG or mutate live/parent/sibling state.
Exercise lifecycle before and after accepted actions, not only synthetic bonuses.
A zero-benefit legal spell pool need not cause AI to cast; positive-value controls
must demonstrate a genuine beneficial outcome instead of forcing bad decisions.
Tests cannot prove missing graphical cues, control routing or whole-match latency.

## Runtime art and ordinary acceptance

`Mods/new-horizons/NewHorizons.nhart` is the selected runtime-art container;
`assets/new-horizons/runtime-art-manifest.json` records portable provenance.
Do not add loose public exports or personal authoring paths. Pack tooling requires
explicit complete inputs and stages artifacts without modifying artist originals.
Preserve existing payload bytes, selection ledgers and recoverable baselines;
failure must not truncate a valid package or partially publish a checkout.

Role bindings come from actual `CSpell::registerIcons`, Hero/icon consumers,
schemas and UI scaling. Current purpose-made spell roles use book44, scroll/
scenario32 and effect/immunity30 where the consumer requires them; schema/template
canvas dimensions are not universal rendered sizes. Internal statuses such as
Arcane Breach and Lucidity use status roles, not fabricated castable book entries.
Native reduction must preserve alpha/contrast and central subjects; corner alpha
alone does not establish uncut edges or margins.

Selection, origin, approval and rendered verification are separate records.
Provisional drafted art is authorized for selection; Final needs approval evidence.
Selected Cabir/Magi/Guild/UI edits and composites belong in NHART, while unchanged
purchaser archives remain external. Follow [asset contracts](../NH_ART_ASSET_SPECIFICATIONS.md)
and [UI style](../NH_HOMM3_UI_STYLE_GUIDE.md).

Validate the committed pack without developer overlays, then ordinary control/
save/AI journeys. [Content acceptance](../NH_CONTENT_ACCEPTANCE.md),
[delivery](../NH_DELIVERY_PIPELINE.md), [integration gaps](../NH_INTEGRATION_GAPS.md)
and [regression guards](../NH_REGRESSION_GUARDS.md) define the remaining gates.
