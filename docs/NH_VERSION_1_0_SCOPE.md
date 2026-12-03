# New Horizons Version 1.0 scope

## Authoritative scope clarification

The current user-supplied gameplay authority is
[private game-design canon](https://github.com/thegandalf196/new-horizons-docs/blob/main/canon/game-design.md). Detailed system sections
in that document override earlier summary lists and older repository planning.
The Markdown is the sole canonical design specification. The legacy Overrides audit
is complete and its historical dispositions remain in
[NH_OVERRIDE_MIGRATION.md](NH_OVERRIDE_MIGRATION.md); the retired source is not a
precedence layer. New amendments belong in the private library's `proposals/`;
[amendment boundary](NEW_HORIZONS_PENDING_CHANGES.md) retains public compatibility
contracts and links the migrated private decisions. Existing accepted decisions
remain in effect until incorporated; unapproved alternatives remain proposals.
Version 1.0 replaces the seven-tier organization with Core, Elite, and Champion.
The standalone Caravan preview is available in Beta 13. Governors, regional
administration and expanded Caravan logistics remain future work outside the
Version 1.0 dependencies.

### Reworks

1. **Primary attributes:** class-based deterministic development and coherent
   scaled formulas/readouts.
2. **Secondary skills:** Basic/Advanced/Expert ranks with ten perk alternatives
   per Skill and at most three acquired perks. The 0.92.0 progression profile
   presents four fixed weighted groups at each ordinary level-up: two Skill
   offers and two distinct perk-parent offers. Choose one advancement; a perk
   offer opens that parent's complete currently eligible pool. Accessible
   perk tiers must be completed in order, with exactly one perk per tier.
   Witch Huts, Scholars and other external Skill
   teaching grant their normal ranks without automatically granting perks.
   Fresh defaults have two Basic Skills and no automatically acquired perks.
   Historical captures retain their original advancement transactions and tiers;
   new source implementation is separate from release validation.
3. **Magic schools:** Light, Nature, Sorcery/Arcane, Havoc, Shadow and Chaos, with
   coherent spell assignments, actual effects, AI support and school/spell UI art.
   School-family artwork alone does not complete the spell system.
4. **Creature progression:** replace the seven-tier organization with
   **Core / Elite / Champion**. Category labels alone do not prove all intended
   creature/recruitment changes complete; pin the remaining faction mappings and
   actual rules before claiming this rework delivered.

### Additions

5. **Commands:** Orders, with separate combat Orders/Spellbook entry controls and
   the established shared hero-action budget. The superseded Doctrine experiment
   is explicitly outside New Horizons and must not be exposed as active gameplay.
6. **Adventure systems:** hero Movement is independent of creature combat Speed;
   Speed and Initiative are separate combat statistics; five neutral Adventure
   Spells use fixed Mage Guild I–V unlocks and a once-per-day casting limit; all
   factions reach Mage Guild V.

## Boundaries and supporting requirements

The experimental single-expeditionary-Hero restriction is not part of Version 1.0.
The [Beta 13 Caravan preview](developers/Caravans.md) covers town transfers and
dwelling shipments. Governors, regional administration, interception and
anti-chaining logistics still have open rules. Adventure-map overlays for those
systems follow their accepted design.

Siege as a spendable resource remains exploratory, not an established economy.
The user's revised Hero-screen layout and associated-ability presentation are the
UI direction; example values/icons/effects are not approved gameplay definitions.

Working AI, save integrity/explicit compatibility, native Linux and Windows product
support, clear integrated UI and required asset provenance remain cross-cutting
requirements. Fun first, balance later does not excuse crashes or inert features.
Incremental previews continue; existing previews and narrow test passes are not
Version1.0 completion. Keep current playable artifacts intact while developing
versioned replacements. This document records scope, not active Goal tooling state,
new ownership permissions, GUI execution authorization or final release approval.

This source supersedes conflicting old mastery, three-ability, governor, and
seven-tier wording for Version 1.0.
Preserve old design/history and compiled save formats until deliberate migration;
do not delete working code simply because the target design changed.
