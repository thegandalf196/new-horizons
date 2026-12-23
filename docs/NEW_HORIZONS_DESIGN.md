# New Horizons implementation contract

## Authority and release boundary

The [private game-design canon](https://github.com/thegandalf196/new-horizons-docs/blob/main/canon/game-design.md) is the sole gameplay
specification; detailed system sections control over conflicting summaries.
The [amendment boundary](NEW_HORIZONS_PENDING_CHANGES.md) retains public capture and
compatibility contracts; selected legacy decisions and unresolved alternatives
are [private](https://github.com/thegandalf196/new-horizons-docs/blob/main/proposals/legacy-amendments.md).
Existing accepted decisions remain in effect; migration does not adopt drafts.
New proposals belong in the private library. The archival DOCX and [Overrides migration](NH_OVERRIDE_MIGRATION.md)
are comparison history, not additional precedence layers.

Version 1.0 includes primary attributes, Skills and their perks, six magic schools,
Core/Elite/Champion creatures and Commands. The standalone Caravan preview provides
town reinforcement in Beta 13. Governors, regional administration, interception and
regional logistics remain future work. The single-expeditionary-Hero experiment is
outside this scope.
Doctrine is retired, apart from narrowly necessary historical-save reading.
The Sorcery roster uses Magic Arrow with Overcharge, not the superseded Magic
Missile summary. See [release scope](NH_VERSION_1_0_SCOPE.md).

Current phase is Phase 2: stabilization and integration. The Phase 1 exit decision
is in [NH_PHASE1_EXIT_AUDIT.md](NH_PHASE1_EXIT_AUDIT.md). The 0.85 experimental
preview was withdrawn and is not a Version 1.0 release candidate.

## Implementation invariants

Fun and working AI take precedence over numerical balance. Experimental numbers
must remain tunable and clearly provisional; correctness, understandable feedback,
crash prevention and save integrity are not optional balance work.

Preserve VCMI licensing and the original-content compatibility foundation in
[NEW_HORIZONS_MVP.md](NEW_HORIZONS_MVP.md). Single-player uses the existing internal
connection and authoritative simulation thread, not a new external server or
loopback transport. UI submits requests; authoritative code validates and changes
state. Ruleset activation and historical saved-rule snapshots must remain explicit.

Current default hero development uses captured
`startingPerksPolicyVersion: 4`.
Every registered default has exactly two distinct Basic Skills, including its
faction Skill, plus one authored Basic perk and an equipped spellbook. The one
deliberate exception, Cuthbert, has three Basic Skills and an explicitly empty
perk row (`usesThreeSkillStart`); captures before it keep their two-Skill rows. The
source registry contains 163 explicit profiles. A Skill permits one Basic,
one Advanced and one Expert perk. Subsequent Skill ranks and perks are separate
advancement choices. Default profiles apply during fresh initialization.
Saved development, later rank grants and explicitly authored scenario Skill
ranks retain their normal precedence.

Orders and spells compete for the shared Hero Action and cost no finite Command
resource. Persistent army Command, slot-tier permissions and enhancement awards
are retired. All seven slots accept ordinary legal stacks; Leadership applies
square-root efficiency to direct creature attacks, including retaliation, rather
than prohibiting large armies. Authority specializes Leadership; Discipline is the
Morale Skill; Warfare specializes Orders. Human and AI use the same captured
rules and damage calculations. See [Hero Action allowances](developers/HeroActionAllowances.md).
The Leadership-efficiency save boundary requires a new game, including from 0.90;
older files are rejected without conversion or deletion, as described in
[Serialization](developers/Serialization.md#current-save-boundary).
Expanded Hero Attack/Defense ratings feed the specified command/formula systems,
not unchanged original creature damage arithmetic.

Class growth totals twenty deterministic primary points per level. Starting
attributes are five times the class vector; base attributes follow
`Attribute(L) = growth * (L + 4)`. Skills add no Attribute points at level-up;
only games started before 0.95.0-beta.1 keep the bonus rolls of Offense, Archery,
Armorer, Spellcraft and Wisdom that they saved. There is no level-ten transition.
Knowledge supplies base Normal Spell Point capacity. The 0.92.0 progression
profile uses four fixed weighted level-up offers and one accepted advancement,
with full live perk pools for the offered parent Skills. Rank and perk prerequisites
remain distinct; external Skill teaching does not automatically grant perks.
Existing captured rank-plus-perk transactions retain their historical policy.

Revised Estates has its own captured policy boundary. Its new catalogue and
kingdom effects must not reinterpret historical acquired IDs or tiers, especially
the Advanced-to-Basic Mercenary Company change. Fresh default replacements are
authored separately. Source integration does not establish native, rendered or
release acceptance.

The six schools are Light, Nature, Sorcery, Havoc, Shadow and Chaos. Preferred
schools are equal rather than Major/Minor weighted: Necropolis Shadow/Sorcery,
Fortress Nature/Shadow. Core/Elite/Champion categorization must preserve physical
armies, recruitment and capacity; capacity never silently deletes creatures.

## Content and visual acceptance

Registration, source-backed coverage and consumer tests are documented in
[NewHorizonsContent](developers/NewHorizonsContent.md). A catalogue entry, tooltip,
active flag, image or focused test is not complete gameplay acceptance.
[Integration gaps](NH_INTEGRATION_GAPS.md) and
[regression guards](NH_REGRESSION_GUARDS.md) separate unresolved interactions
from protected invariants. [Delivery pipeline](NH_DELIVERY_PIPELINE.md) defines
candidate and distribution gates.

Follow [Heroes III UI style](NH_HOMM3_UI_STYLE_GUIDE.md) from the outer frame
inward. Live labels, numbers and controls remain code-owned. Concept art conveys
layout intent, not new rules or rights clearance. Actual native-resolution
rendering is required for visual acceptance.

Selected runtime visuals are delivered through `Mods/new-horizons/NewHorizons.nhart`,
with portable selection/origin/approval records. This includes selected Cabir,
turbaned Magi, Guild composites and custom UI resources; original-based editing
does not make selected runtime art automatically private-only. Unchanged purchaser
archives remain external. Preserve local masters, alternatives and review materials;
do not publish loose runtime exports or rebuild the pack from incomplete inputs.
Provisional purpose-made drafts may be selected under the current authorization;
selection, approval and rendered acceptance are distinct. Final requires approval
evidence. See [asset specifications](NH_ART_ASSET_SPECIFICATIONS.md) and the
[asset register](NH_UI_ASSET_STATUS.md).

Convenience additions such as QS/QL and creature status/ability icons must preserve
existing keyboard actions and gameplay. Review compatible Extras components and
their individual provenance rather than treating public availability as a license.
See [Extras integration](NH_EXTRAS_INTEGRATION.md).
