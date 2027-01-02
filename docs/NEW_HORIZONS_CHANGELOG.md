# New Horizons changelog

This is a player’s guide to what changes when coming from **Heroes III Complete**.
The first entry collects the main differences; later entries will track additions
and revisions as the game develops.

For individual perk effects, spell formulas, creature statistics and Order rules,
read the [player wiki](https://github.com/thegandalf196/new-horizons/wiki/Home).

## Unreleased

## 0.98.3 — Released 2027-01-02

Authentic Spellbook Swirl Backdrop and Singular Unit Labels

0.98.3 is a Stable patch release on top of 0.98.2. **Saves from 0.98.0–0.98.2 load normally** (save format 1229, minimum accepted 1228).

- **Authentic spellbook swirl backdrop:** Replaced the 0.98.2 procedural oval behind custom New Horizons spell icons (such as *Entangle*) with the authentic Heroes III spellbook swirl extracted at runtime from the player's own installed `SPELLS.def` (per-pixel mode across original frames `0..69`, cached in memory for the session; zero original-game pixels stored or redistributed).
- **Singular spellbook unit labels:** Fixed `"1 rounds"` → `"1 round"`, `"1 turns"` → `"1 turn"`, and `"1 effects"` → `"1 effect"` on spellbook cards and popups (e.g. *Entangle* now reads `Root 1 round`).

## 0.98.2 — Released 2027-01-02

Indomitable Spirit, Spellbook Swirl & School Colors, and Compact Spell Popups

0.98.2 is a Stable update on top of 0.98.1. **Saves from 0.98.0 and 0.98.1 load normally** (save format 1229, minimum accepted 1228).

- **Lady Hortenilla — Indomitable Spirit:** Replaced her former Speed specialty with *Indomitable Spirit*. Creatures in her army are immune to negative morale, and their chance to trigger positive morale is increased by 50%, plus 10% more for every 4 hero levels. Includes a new transparent golden eagle-on-shield specialty icon (`44×44` and `32×32`).
- **Spellbook school diamond colors:** Matched all six centered school diamonds to the real bookmark colors (`Light` gold, `Shadow` violet, `Nature` green, `Havoc` orange-red, `Sorcery` cobalt blue, `Chaos` crimson).
- **Spellbook swirl backdrop:** Added a subtle warm-brown symmetrical cartouche backdrop behind custom transparent spellbook icons with zero runtime disk overhead.
- **Compact right-click spell popups:** Direct-damage spell popups now use a single-line heading, drop duplicate summary prose, and display a succinct `Formula:` block listing base damage, Spell Power, and every active multiplier (School rank, Spellcraft, Empower, Specialty, Hard Leadership, and Final damage).

## 0.98.1 — Released 2027-01-01

Spellbook Layout, AI Hazard Avoidance, Hard Leadership Balance and Fixes

0.98.1 is a Stable update on top of 0.98.0. **Saves from 0.98.0 load normally** (save format 1229, minimum accepted 1228).

- **Native compact spellbook layout:** Centered school diamond above each spell name, mana orb with numeric cost, thin ornamental divider, one-icon-one-meaning effect glyphs, and a slashed-shield indicator (plus right-click popup note) for spells that ignore Magic Resistance. Removes redundant corner crests on the six-school book while keeping legacy four-school tabs unchanged.
- **AI battle hazard avoidance:** The combat AI now accounts for moats, Fire Walls, and visible Land Mines or Quicksand along walk paths (ignoring hidden traps, with flying units checking only their landing tile).
- **Hard Leadership spell balance:** Added static Hard Leadership multipliers for hero-cast damage spells (65%) and summoning spells (55%), applied consistently in combat, spellbook tooltips/popups, and AI damage estimates, and updated the Hard Leadership mode help text. Summons do not count against Leadership.
- **Caravan order defaults:** Ordering creatures to caravans from dwellings or towns no longer leaves one creature behind by default (hero-to-hero exchanges remain unchanged).
- **Academy Mage Tower layering:** Placed the Mage Tower (`dwellingLvl5` / `dwellingUpLvl5`) behind Mage Guild levels 1–5 and the Wall of Knowledge (`z = -2`) so the base blends cleanly at every guild level.
- **Cabir workshop dwelling animation:** Fixed map dwelling flickering so only the furnace interior fire animates.

## 0.98.0 — Released 2026-12-31

Stances, Commands and Champion Classes

0.98.0 is a Stable release. It brings the changes of 0.98.0-beta.1 and 0.98.0-beta.2, listed below, to the Stable track.

**Games saved in 0.95.0 or any earlier Stable version do not load.** Finish them in the version that began them. 0.98.0 writes save format 1229 and accepts format 1228 and later.

## 0.98.0-beta.2 — Released 2026-12-31

Double Cast, Implosion and Genie Wishes

**Saves from 0.98.0-beta.1 load.** 0.98.0-beta.2 writes save format 1229 and accepts format 1228 and later. Games saved in 0.97.0-beta.4 or earlier do not load.

- **Auto Combat respects Double Cast after you hand over a battle.** If you have already cast a spell,
  the computer chooses a different spell or lets the creature act. This prevents the server error
  that appeared when the computer tried to repeat your spell.
- **Implosion pulls nearby stacks into a violet blast.** They slide one hex towards the target
  as the vortex collapses. If an attack of opportunity interrupts a pull, the survivor slides
  after the strike.
- **Genies and Master Genies under Iona cast random Wishes by default.** Choose Bestow Luck or Turn of
  Fate on the action bar to cast it instead. A Wish can now grant Vampirism when you click either
  hex of a Naga or another large creature.
- **Cabir Repair** now works when you click the damaged creature on the battlefield.

## 0.98.0-beta.1 — Released 2026-12-31

Stances, Commands and Champion Classes

**Games saved in 0.97.0-beta.4 or earlier do not load.** Finish them in the version that
began them. 0.98.0-beta.1 writes save format 1229 and accepts format 1228 and later.

- **Orders are now stances and Commands.** A stance is for the whole army and stays in force until you choose
  another: Hold the Line, Spread Out, Press the Attack or Volley. Each has a gain and a price. A Command is for one stack
  and one round: Second Wind, Focus Fire, Feint or Stand Ready. The Orders window shows both rows with your hero's
  own numbers. The stance of both armies stands under the hero portraits in battle and in the creature window. In
  the hero window you choose the stance in which each hero begins battles.
- **Authority raises Leadership less.** Its ranks give +10%, +20% and +30% Leadership, instead of +15%, +30% and
  +45%. Its perks give what they gave before.
- **Heroes choose a champion class at level 15.** Every class has two, for example Marshal or Paladin for a
  Knight. The choice is final. The champion class gives one passive and replaces the class name; the chances for
  Attributes and Skills stay those of the base class. Click or right-click the class name in the hero window to
  see both. A hero who begins above level 15 chooses on the first turn.
- **The hero panels in battle show the level and the class of both heroes** under the portrait. Right-click it to read what
  the hero's champion class gives.
- **The War Machine Factory on the adventure map is now a Siege Workshop.** It no longer sells war machines. Instead it
  permanently gives each visiting hero +20 Siege and +20 Supply, once per hero at each Workshop. That is as much as one
  rank of War Machines and one of Quartermaster. Computer heroes visit it like a Mercenary Camp. Towns sell war machines as before.
- **The Wisdom perk Archmage is now called High Magic.** Archmage is a champion class of the Wizard.
- **Hero Attributes are small numbers again.** A hero starts with 6 points in all and gains 1 point at each level.
  The class decides how likely each Attribute is. Click the class name in the hero window to see the class's chances
  for Attributes and Skills. The point of a level is settled when the game begins, so loading a save does not change it.
- **A hero's Attack and Defense count for the creatures again.** Each point adds 1 to the Melee and Ranged Attack or
  the Defense of every creature in the army, war machines and town towers included. Orders use the same points as before.
- **One point is worth about what twenty were before.** Spells, Orders, Faith, towns and items were fitted to the small
  numbers. Items and buildings that gave 15 to 20 points now mostly give 1.
- **Combat spells cost much more Mana.** Level 1 spells cost 6 to 9 Mana, level 2 mostly 12, level 3 mostly 18, level 4
  about 24 and level 5 from 33 to 45. Discounts apply to the new cost. Empower Spell works on spells that cost 18 or
  more. Adventure spells, the Boots of Levitation and the Angel Wings keep their prices.
- **Transfigure Matter is weaker.** The Diamond Golems have 40 + 20 x Spell Power + 25 x obstacle hexes Health in all,
  half of what they had. A hero can have only one such stack: the spell cannot be cast again while its Golems live.
- **Knowledge gives 10 Mana a point.** A hero recovers 1 Mana a day for each point
  of Knowledge. Mysticism doubles that, and items that recover Mana add to it.
- **A hero can have 0 in an Attribute.** Without Knowledge there is no Mana. Without Spell Power only the
  fixed part of a spell works, and a spell with a duration lasts one round.
- **Discounts on spells round to the nearest whole Mana.** A discount always takes off at least 1 Mana from a spell
  that costs 3 or more. No spell becomes free this way.
- **Four specialties give Attributes by level.** Thane gains 1 Spell Power and 1 Knowledge every 6 levels,
  Brissa 1 Spell Power every 4, Tiva 1 Knowledge every 4 and Terek 1 of everything every 10. Brissa no longer
  gains Spell Power from victories.
- **Heroes placed on a map with experience get the points of their levels.** On maps made in the map editor's own
  format such a hero had the level but only the starting Attributes, Skills and perks. This includes prisoners and
  tavern heroes. A campaign hero whose Attributes do not travel now also gets the points of its level.
- **The first start after an update no longer takes minutes.** The game used to copy its artwork into thousands
  of small files whenever an update changed a picture. On a slow disk that could take up to ten minutes.
  It now reads the artwork straight from its own file, which it still checks at every start. The old copies
  are removed over the next starts, and that frees their disk space. The game uses about 45 MB more memory.
- **Loading a save no longer changes what a hero is offered.** The Skills and perks of a hero's next level could
  differ when you loaded the game and did other things first. They are now settled when the
  game begins, for every hero and every level.
- **Magic Arrow has no Overcharge any more.** It is an ordinary spell with one price. It costs 6 Mana, deals 60% of the
  damage of Ice Bolt, and ignores Magic Resistance. Immunities and Spell Grounding still stop it. Creatures that cast it deal the
  damage they did before.
- **The Sorcery perk Overcharger is now Twin Arrow.** Magic Arrow also strikes the enemy stack nearest to the target for
  half of the damage it would deal to that stack. The second arrow ignores Magic Resistance too. The status bar shows
  both numbers before you cast.
- **The Havoc perk Demolitionist is now about war machines.** Your Havoc spells deal 30% more damage to enemy war
  machines. It no longer adds damage to walls.
- **The Havoc perk Meteorologist adds 75% to the damage of Meteor Shower to walls** and fortifications instead of 25%.
- **Astral begins with Basic Sorcery Magic and Twin Arrow** instead of Basic Spellcraft and Concentration.
  Cyra begins with the perk Temporalist instead of Overcharger.
- **A two-hex creature no longer gets stuck on top of another.** With Shroud of Malassa or
  Passing Lines, a creature walks through other units. A Dendroid could root a two-hex one while its back half was
  still on another unit, and that unit could then not be attacked. A creature now draws no attack of
  opportunity until all of it is clear of the unit it walks through.
- **A hero stopped on the way no longer tries to walk on from the wrong place.** When something hidden
  by the Fog of War stood in the way and the fight was over at once, the rest of the route was
  still tried and refused. The computer then gave up that goal for the day. Now it plans a new route.
- **A hidden enemy trap no longer refuses your Demonic Gate or placed spell.** A Gate, Land Mine, Quicksand or
  Fire Wall aimed at a hex with an enemy trap you could not see was refused, which gave the trap away and cost the
  computer its action. Now the spell is laid on the same hex, and the Gate opens: the creatures that
  arrive set the trap off as if they had walked onto it. Traps you can see still block the hex.
- **Orcs under Jabarkas count as melee troops everywhere.** The creature window of the army no longer
  lists shots and item effects for ranged attacks for them, and the computer no longer buys or
  chooses things for shooters on their account.
- **A creature under Berserk no longer loses its turn when parasites hatch.** It chose its attack before
  the flies burst from the dead. When they took the hex it was going to, the attack was refused.
  It now chooses once they are there.
- **Summoned creatures can win a battle for you.** When they were the only ones left alive, the battle counted as a
  draw, in a Tournament fight too. Now their side wins, and a draw needs both sides to be dead. They still leave after the
  battle, so a hero who has no other troops goes back to the tavern, as after a retreat, and takes neither the place nor
  the loot.
- **The enemy's faction Tent and Ammo Cart have their own look on the battlefield.** They were drawn as the ordinary
  tent and cart, and the turn order showed the ordinary portraits. Only the creature window had the right picture.
- **Frailty has the look and sound of a weakening curse.** It borrowed the effect of an unrelated spell.
- **A perk lent by an item now looks different from a learned one.** It has a green frame and a green name,
  stands in the last free slot with the words "Slot free", and its right-click text names the item.
- **Neutral army size is explained better.** A right-click on it in the NH Options says which armies it reduces
  and how it differs from the Monster strength of a random map.
- **The Monster strength buttons of a random map say what each choice does.** A right-click tells which treasures
  are guarded and how strong the guards are compared with Normal.
- **Charge, Riposte, Brace and Vanguard are gone.** The perks and items that named them now work with the nearest
  stance or Command. Spearhead and Shock Assault work under Press the Attack. Countercharge and Vengeance strengthen
  Stand Ready. Combined Arms adds 10 points to Focus Fire and to its maximum.
- **Some perks and the prayers belong to Commands, not to stances.** Veteran Commander, Decisive Orders, Unbroken Ranks,
  Commanding Presence, the prayers of Consecrated Arms and Divine Mandate's gifts come with Second Wind, Focus Fire, Feint and
  Stand Ready only. The bonuses for your first Command of a battle also wait for one of these.
- **A stance counts against hero spells too.** Spread Out lowers the damage of every damage spell of the enemy hero,
  and Volley raises it, whichever spell it is.
- **A Command kept into the next round keeps all its parts.** With Iron Will, Unbroken Command or the Marshal's Panoply,
  Feint and Stand Ready last for the whole next round, also after the stack has acted. Focus Fire still ends for each
  stack when it has acted.
- **Computer heroes use stances too.** They choose one for each battle from the two armies, and change it when another
  is worth more than a Command or a spell.

- **Computer heroes no longer destroy both armies.** They do not cast a damage spell, such as Armageddon, that would kill
  the last of their own creatures.
- **In a Tournament the computer saves for its next dwelling.** When one can stand before the fight, its towns no longer spend
  that Gold and those resources on lesser buildings, and trade surplus towards it over several days. The higher the
  chess piece, the further ahead it saves; the Pawn builds what it can pay today, as before.
- **You choose how rich a random map is.** The new button **Richness...** on both random map pages opens a window
  with levels for mines, mines near the town, mine guards, treasure, resources, artifacts, spell scrolls, Pandora's
  Boxes, creature dwellings, creature banks, hero training, bonus places and Seer's Huts. Normal is the map as its
  template makes it.
- **Tournament maps start with many mines near the towns.** Each side finds a mine of every rare resource in the
  zone of its town, and has about twice as many mines as before. Set **Mines** and **Mines near the town** to Normal for the earlier maps.
- **A hero's bonuses to spell damage add up instead of multiplying.** Two bonuses of 50% give +100%, not +125%. Hero
  Luck and what the target does to the damage still multiply it, and healing and the spells of creatures work as before.
- **The same seed gives the same random map.** With the same settings, a seed used to make another map each time.
- **The hero card on the adventure map keeps its Mana inside the frame.** It shows current and maximum Mana, with the
  buffer in the first number, for example 75/50.
- **"Use as default" keeps your settings after a restart.** Turn timers, Extra Options and Fog of War were lost
  when the game started again.
- **The unit timer has no line of its own when only one person plays.** It runs only in battles between people.
- **Cabirs have their own dwelling on the adventure map.** It used the picture of the original Gremlin dwelling.
- **The small icons of the Magi and Arch Magi show the whole head.**

## 0.97.0-beta.4 — Released 2026-12-29

A Two-Step Lobby, Three Difficulty Choices and Tournaments on Random Maps

**Saves from 0.94.x, 0.95.0, the 0.96.0 and 0.97.0 betas and Beta 23 to Beta 26
load**, and a tournament in progress goes on. 0.97.0-beta.4 writes save format 1225
and accepts format 1209 and later. A game saved in it does not open in
0.97.0-beta.3 or earlier versions.

### New game

- **Setting up a game has two steps.** First choose the scenario or set up a random map,
  and see small pictures of its surface and underground. **NEXT** leads to the players: their towns, heroes,
  bonuses and handicaps, with the difficulty beside them. BACK returns to the map and
  keeps every choice. A double click on a scenario also goes to the players.
- **One Options window holds every option.** Its three pages are NH Options, Extra Options,
  and Turns and Timers. Show Advanced Options and Turn Options are gone.
- **"Use as default" and "Restore defaults" work for all three pages.** Extra Options and
  turn timers are now kept with your default. Extra Options you had already changed are
  carried over once, and then "Use as default" is on. Simultaneous turns are not offered.
- **In a tournament the seats show who plays.** The computer you meet is called Rival, and
  the seats that take no part are grey. Click a grey seat to make it the rival.
- **The difficulty is now three choices.** Under **Computer's Play** a chess piece sets how
  well the computer plays. **Your Starting Resources** and **Computer's Starting Resources**
  are Lavish, Ample, Fair, Meagre or None, each on its own. They stand beside the players.
  Choose them with the arrows; right-click explains each one and lists what every step gives.
- **The piece decides how well the computer plays.** The King plays as the computer did
  so far, and the Queen almost so. Rook, Knight and Pawn step by step look less far ahead,
  take only safer fights, go after only nearer players and fight their battles with less
  care. Knight and Pawn also hire fewer heroes. None gets fewer resources or makes
  mistakes on purpose. How far apart the pieces are will be measured and adjusted in the
  next betas. Wandering creatures and your own automatic combat fight as well as before.
  The piece also decides which objects and events appear on maps that make them depend
  on the difficulty.
- **The steps give the same to you and to the computer:** 30,000, 20,000, 15,000, 10,000 or no
  Gold, with other resources to match.
- **The difficulty no longer changes the computer's income.** Pawn took a quarter of its Gold;
  Queen and King added a quarter and a half, and other resources. Wandering creatures also no
  longer flee more easily on the lowest level. For a richer or poorer computer, set its
  handicap. This applies to campaigns too, and the income to older saves.
- **New games begin with King, Ample for you and Meagre for the computer.** You start as on
  Knight before. The computer has 2,500 more Gold than it had there, 10,000 instead of 7,500.
  The game remembers your last choices.
- **The rating counts all three.** It is the average of the piece and your resources, plus 10
  points for each step the computer starts above Meagre, or minus 10 for None.
- **Campaigns have one difficulty,** which sets the piece and your resources. So the computer
  now plays less well in the easier scenarios. It starts with Meagre. That is more Gold than
  before on the two lowest levels: 10,000 instead of 5,000 or 7,500. From Rook up its Gold is
  the same, but it has 10 Wood and Ore instead of 15, and 4 of each other resource instead
  of 7.
- **In older saves the computer plays as fully as before,** whatever the piece. The card shows
  "As saved" for the computer's starting resources, because those saves do not record them.

### Tournament mode

- **The score stands above the hero box.** The score and the days until the next fight have
  a panel of their own in the right column, instead of a corner of the map. Click or
  right-click it for the whole schedule, as before. Screens without room there keep the corner.
- **Random maps made for a tournament.** The Random Map page of a tournament now has the
  option **No contact between the sides**, on at first. The map has two lands with a border
  that nobody crosses, not even with Fly or Dimension Door, so the heroes meet only in the
  scheduled fights. Both spells work as usual inside a land. The sides get the same number of
  towns and mines and the same kinds of treasure, but not the same map. There are three
  templates, for sizes M to XL. Switch the option off for an ordinary random map.
- **A hero beaten by neutral troops returns to town.** The hero reappears in your nearest town
  with levels, skills, spells and artifacts, but without an army, and cannot move until the next
  day. This holds for both sides. Without a town, or with **Beaten heroes return to town** off in
  the Tournament window, the match is lost as before. Saved tournaments keep the rule they began with.

### Creatures

- **Speed no longer decides who acts first.** Speed is how far a creature moves, and
  Initiative is when it acts. Most creatures start with an Initiative equal to their
  Speed, but until now every Speed bonus also moved them up the turn order. It no longer
  does. Their Initiative stays the same unless an effect names Initiative.
  - **These now give or take Speed only**: Horn of the First Charge, Horn-Toe Boots,
    Dragonbone Greaves, Power of the Dragon Father, the native terrain bonus,
    Unrelenting, Divine Purpose, Teleporter, Frenzied Curse, and the specialties of
    Lady Hortenilla, Fiona, Voy and Ciele.
  - **Suppression and No Escape** also take Speed only, and now they shorten the target's
    next move by 1 and 2 hexes. The loss lasts through the target's next activation, and
    Waiting does not end it. Before, it ended before the target moved. The Speed part of
    the Water Tide's slowing attacks and of Riptide follows the same rule.
  - **These still change both**: Slow, Doom, Ring of the Wayfarer, Necklace of Swiftness,
    Cape of Velocity, Dragon Wing Tabard, Royal Supply Wagon and creature specialists.
  - **These changed Initiative twice for most creatures and now do it once**: the Air
    Tide, the slowing attacks of the Water Tide, Riptide, and Gunnar's Running Start.
  - **Feathered Sky-Cowl** now gives +1 Initiative to all your flying creatures. Most
    of them got nothing before.
  - Saved games follow the new rule as soon as they are loaded.

### Computer players

- **The computer judges neutral armies better.** Its estimate now rests on about 60,000 fights
  and covers every creature. Faeries and Sprites count for half as much again as before. Before it
  attacks a wandering army, it learns the exact number, as you do when you are asked.
- **The computer risks its tournament hero less.** It leaves neutral armies alone that are too
  strong for its hero, and keeps a wider margin in the last week before a fight, or with a
  small army when a beaten hero would be lost.
- **Computer players value Movement items again.** They judged boots and gloves by the
  original numbers, at a tenth of their worth.

### Adventure map

- **Places that give Movement no longer hand out days of it.** Their amounts were still
  the original ones, although a step now costs a tenth as much. An Oasis gives 80
  Movement instead of 800. A Fountain of Youth, Rally Flag, Watering Hole or Stables
  gives 40 instead of 400. The Stables' weekly bonus is 40 a day and a Lighthouse adds 50
  at sea. A starting hero has about 200 a day. Boxes, events and scripts of
  imported maps that name an amount of Movement are converted the same way.

### Spells

- **Force Lance's description gives its real damage**: 100 + 2 x Spell Power, not 20 x.
  The spell itself is unchanged.
- **Damage spells state their formula.** Magic Arrow, Ice Bolt, Lightning Bolt, Fireball,
  Frost Ring, Inferno, Meteor Shower, Armageddon, Land Mine and Fire Wall showed the
  original game's text, with bonus damage at higher rank that they do not give. Bless
  and Teleport no longer describe the original game's rank effects either.

### Interface

- **Saves from a newer version are kept.** After going back a version, Load Game offered to
  delete them. It now lists them in grey as "made by a newer version", and never offers to
  delete them. For saves too old to load, the question names their number and folder, and
  Enter or Escape keeps them. Damaged saves are left out of the list and are not deleted either.
- **The Windows launcher shows the game's icon on the taskbar.** It showed the PowerShell
  icon. Setup shows its own icon, and pinning either one pins the right program.
- **Updates on Windows also renew the programs you open.** An updated installation kept its
  first new-horizons.exe and Setup.exe, with their old icons. They are now replaced the
  first time the updated launcher opens. A pin or shortcut may show the old icon until
  you make it again.
- **Saves on Windows are in your Documents folder.** Look in My Games\nh\Saves, or
  Saves-Beta for the beta. The first start copies your saves there and leaves the earlier
  ones where they were. If Documents cannot be used, the game keeps the earlier folder.
- **The window before a fight shows the threat.** When your hero is about to fight a neutral
  army, the window with both armies also says how dangerous the fight is, from Effortless to
  Impossible. It is the rating you see when you right-click the army on the map.
- **Load Game opens at your newest save.** Open it while you play, and the list shows the
  folder of that game with its newest save selected, quick saves and autosaves included.
  From the main menu it selects the newest save of all.

## 0.97.0-beta.3 — Released 2026-12-28

A New Game Menu and Creature Spells

**Saves from 0.94.x, 0.95.0, the 0.96.0 and 0.97.0 betas and Beta 23 to Beta 26
load**, and a tournament in progress goes on. 0.97.0-beta.3 writes save format 1222
and accepts format 1209 and later. A game saved in it does not open in
0.97.0-beta.2 or earlier versions.

### Artifacts

- **The Artifact Merchants of your towns stock what you are collecting.** At the start
  of each week, each one keeps a slot for a missing part of the combination artifact
  that your heroes are closest to completing. If no part of it can be sold on this map,
  the merchant looks at the next closest one. The price is the ordinary one, and rivals
  get the same service.

### Fog of War

- **Heroes walk more smoothly with Fog of War on.** Each step of a hero took much longer to
  draw than without fog, on every kind of land and most of all on lava. A third to a
  half of that extra time is gone.
- **Campaigns can have Fog of War.** Switch it on under Extra Options on the campaign
  screen. It is off at first, and your choice is kept for the next scenarios.

### Interface

- **Choose what to play in the New Game menu.** The entries are now Classic, Tournament,
  Battle and Campaign. Classic is the former Single Scenario, and Battle opens the Battle
  Mode that had a button beside the scenario list. The Tutorial entry is gone from this menu.
- **The hero box beside the map shows level and experience.** A new row under the
  portrait has the hero's level and a bar with the progress to the next one.
  Right-click it for the exact numbers. On low screens without room for the row, the
  level stands beside the name and a thinner bar below the attributes.
- **New Horizons has a new icon, and the installer its own.** The game's is a shield with
  the initials NH.

### Tournament mode

- **Tournament has its own entry in the New Game menu.** Choose the scenario or random map
  as usual: the match is already a best of 3 with fights on days 14, 28 and 42. The
  Tournament button on the right changes the format, the rival and the days. The switch in
  NH Options is gone. The OK button of the schedule window is now the gold one of the
  other blue windows.
- **Set the fights by their interval.** Choose the day of the first fight and the time
  between fights: 1, 2 or 3 weeks, or 1 month. The other days follow. Choose Custom to
  set each day yourself, as before. The last fight can now be as late as day 196, so a
  best of 7 with a month between fights has room.

### Creatures

- **Genies cast the spells of New Horizons.** Their wishes still came from the original
  spell list, with Haste, Stone Skin, Prayer and others that heroes can no longer learn.
  A blessing is now Bless, Holy Armor, Guardian Spirit, Divine Retribution, Vampirism,
  Sanctuary or, on a shooter, Focus Magic. A Master Genie's curse is Curse, Slow,
  Misfortune, Sorrow or Forgetfulness.
- **Dragon Flies weaken Defense again.** Their hits still tried to cast Weakness, which no
  longer exists, so nothing happened. Each hit now casts Frailty: the target loses 10% of
  its base Defense, up to 60%, until the battle ends or the curse is dispelled.
- **Enchanters cast Holy Armor and Frailty.** These replace Haste, Stone Skin, Air Shield
  and Weakness; Slow and Bless stay. Each spell now reaches the whole side.
- **Storm, Ice, Plasma and Magma Elementals cast Holy Armor** on an ally in place of the
  old Protection spells. Computer players use it too.

### Adventure map

- **Pandora's Boxes on random maps teach spells you can learn.** Boxes with spells could
  hold spells that New Horizons no longer has, and those taught nothing.

### Combat

- **A petrified stack no longer strikes back.** When a Pre-emptive Strike petrified a
  stack that was about to answer, it still answered. It now stays petrified and does not.
- **Neither does a petrified attacker strike.** An attacker that Brace or a Pre-emptive
  Strike petrifies before its blow loses that blow, and its action is spent. The defender
  has nothing to answer and keeps its retaliation.

### Computer players

- **Computer heroes remember who they just saw.** With Fog of War, a computer hero that
  walked away from a stronger enemy forgot it at once and could stop within its reach.
- **Computer heroes judge better how far an enemy gets.** An army on its home
  ground comes further in a day than one on foreign ground.

## 0.97.0-beta.2 — Released 2026-12-27

Tournament Mode

**Saves from 0.94.x, 0.95.0, the 0.96.0 betas, 0.97.0-beta.1 and Beta 23 to Beta 26
load** and continue as ordinary matches. 0.97.0-beta.2 writes save format 1221 and
accepts format 1209 and later. A game saved in it does not open in 0.97.0-beta.1
or earlier versions.

### Tournament mode

- **Play any map as a tournament.** Turn it on in NH Options before a new game. You and
  one computer rival have one hero each and meet in fights on days you choose: best of
  3, 5 or 7. The first to win most of the fights wins the match.
- **A fight costs nothing.** It takes place in the morning on open ground, and nobody can
  flee or surrender. Afterwards both armies, spell points and artifact charges are as
  they were, and nobody gains experience or spoils. The attacker changes from fight to
  fight. A draw is fought again the next morning.
- **Your hero is your match.** There is no hiring and no Town Development. A side that
  loses its hero or its last town on the map loses at once. On a map for more players,
  you choose the rival, and the other seats stay empty and their towns neutral.
- **The computer prepares for each fight.** Before a fight day its hero gathers the troops
  of its towns and restores its spell points. It avoids close fights that could cost it
  the match, and hunts your hero when it is clearly stronger.
- **The adventure map shows the score** and the days until the next fight. Click it for
  the whole schedule.

### Creatures

- **Cabirs breathe while they stand.** The Cabir and the Cabir Master were still between
  their moves. They now have a gentle standing motion like the other creatures.
- **Living Armor stands naturally.** Its standing motion ran ten times too slowly, and
  its occasional move played after almost every breath. Both now match the original
  creatures.

### Adventure Spells

- **Town Portal works again.** It asked for more Movement than most heroes have in a
  whole day and said the hero was too tired. Any hero with Movement left can now cast
  it. It still ends the hero's movement for the day. Computer players can use it again too.

### Saved games

- **Quick load works on every random map.** When the number of players was left random
  and the map got fewer than its template allows, the Quick Load button stayed grey
  after a quick save and F9 did nothing. Quicksaves made on such maps before this fix
  can be loaded too.

### Fog of War

- **You see where a rival hero was last seen.** When a rival hero leaves your sight, a
  faded picture stays at that place. Point at it to read how long ago that was, and
  right-click it for the army as it looked then. It goes when you see the place or the
  hero again, and after 7 days.
- **A loaded game keeps a rival's caravans secret.** After loading, a rival's creature
  dwelling out of your sight could show how many creatures a caravan had left there.
  It now shows what you last saw.

### Adventure map pictures

- **Flags show at the edge of the map.** The flag of a Windmill, Water Wheel or
  Mystical Garden in the top rows of the map was cut off. The structure now shows
  whole, over the stone border.
- **No black marks beside Academy towns.** The shadows of Academy towns on the
  adventure map were solid black instead of half transparent, and the town showed
  shadows of flag poles that it does not have.

### Interface

- **Moving artifacts and troops is much faster.** The hero window and the window where two
  heroes meet took a moment to answer after every artifact or creature stack you moved.

### Artifacts

- **Every artifact shows its name when you right-click it.** The name was missing on
  the new and the changed artifacts.
- **The line under the name says where the artifact is worn,** such as Helm, Ring,
  Both Hands or Miscellaneous.

### Computer players

- **A computer hero no longer waits for ever beside creatures that offer to join.** When
  they asked for Gold and its army had no room, it accepted again every day and did
  nothing else. It now fights them.

## 0.97.0-beta.1 — Released 2026-12-27

Fog, Flags and 126 New Artifacts

**Saves from 0.94.x, 0.95.0, the 0.96.0 betas and Beta 23 to Beta 26 load**, and keep
playing without Fog of War. 0.97.0-beta.1 writes save format 1219 and accepts
format 1209 and later. A game saved in it does not open in earlier versions.

### Crashes fixed

- **The campaign screen no longer closes the game.** This could happen when the mouse
  passed over a campaign's picture.

### Fog of War

- **New games start with Fog of War.** Switch it off in the NH Options tab. Campaigns
  play without it for now. Land you have explored but do not watch now turns dark and
  pale, on the map and on the minimap. You see it as you last saw it: mines keep the
  flag they had, beaten guards still stand, and heroes who walk there are not shown.
  It becomes current when you see it again.
- **What you watch.** Heroes, towns and everything that carries your flag watch the
  land around them. A town watches 7 tiles, 9 with a Fort, 11 with a Citadel and 13
  with a Castle.
- **Computer players follow the same rule.** They know only what they have seen.
- **Caravans leave by the map you know.** A town sends its caravan when you know an open
  way. If something out of your sight has closed it, the caravan takes another way or
  waits until the way is open, and the In Transit page shows it as Blocked.

### Adventure map

- **Windmills, Water Wheels and Mystical Gardens take your flag.** The first
  visit raises the flag and pays at once. From then on the structure delivers its
  goods to you at the start of every week, without a visit, until an enemy hero
  takes the flag. Each structure pays once a week, whoever holds it; the
  right-click text says whether this week is already paid. Unowned ones fly a
  grey flag.
- **Tax Collector and Gold Sniffer still reward a visit there.** Once a week each
  of the two collects its bonus on top of what the structure delivered. On the
  visit that raises the flag for the first payment you get the bonus at once.
- **They are listed in the kingdom overview and in the world view.** With Fog of
  War, you see two tiles around each one you own. They take flags without it too.
- **In older saves they start unowned.** The next visit raises the flag.

### Battle

- **Status words no longer cross the frame of the creature panel.** HOLDING,
  DEFEND, WAIT, SHIELD and the others stand at the top of the portrait.
- **A Fire Wall burns on all three of its hexes.** Only the first hex showed a
  flame, although the other two hurt just as much.

### Computer players

- **With Fog of War, computer heroes look before they enter.** A hero on its way to
  a town or garrison out of sight stops where it sees the place and decides again.
- **A new day starts sooner still.** The pause between the last turn of a day
  and the next day fell from about 107 to about 75 milliseconds in the same long
  measured game.
- **Computer heroes lay traps where they may.** They no longer try to place Land
  Mines, Fire Walls or Quicksand in a moat, which cost them the attempt.
- **Computer players value the new artifact effects,** and count an effect only
  for the creatures of their army that it reaches.

### Artifacts

- **126 new artifacts.** They appear on random maps, in rewards and at the
  Artifact Merchants. Each has one or two effects that its text states in full.
  - **Two-handed weapons and staves** take the place of a weapon and a shield.
    One sweeps through a second enemy, one makes the fallen rise as Skeletons
    until the battle ends, one Slows all that its Frost spells hurt.
  - **Items that lend a perk** to a hero who has the Skill at the right rank.
    With the Splitlight Prism you choose the perk yourself, once a week.
  - **Items for Siege and Supply** help your war machines, your Tent and your Cart.
  - **Items for the map**: passage without a fight, cheaper buildings, Gold for
    towns without a hero, more Movement on difficult land.
- **Six new combinations.** Collect all the parts and put them together.
  - **Homeland Regalia**: the Skill that only the hero's own town teaches is
    almost one rank stronger, and it has one more effect. The artifact window
    shows what it does for your hero.
  - **Marshal's Panoply**: the first Order in each battle also holds through the next round.
  - **The Living Wall**: your stacks can retaliate once more each round while they Hold.
  - **The Breaker's Harness**: your Catapult fires once before the battle when you attack a town.
  - **The Four Elements**: after a damaging spell of one element, the next of a
    different element deals 20% more damage.
  - **Vestments of the Night**: the first spell of the enemy hero in each battle
    costs twice its Mana.
- **There is a Tome for each of the six Schools,** and all of them can be found
  again. The Tomes of Shadow and Chaos are new.
- **Artifacts together have limits:** 60% more damage for one element, 40 Siege
  and 40 Supply. The texts of these artifacts say so.
- **Eighty-one artifacts have a clear effect of their own.** Most of them gave
  only points of Attack, Defense, Spell Power or Knowledge before. Damage
  percentages add to the other damage bonuses of an attack.
  - **Centaurs Axe**: +2% melee damage for each hex a creature moves before it attacks.
  - **Blackshard of the Dead Knight**: +10% damage against living enemies.
  - **Greater Gnoll's Flail**: melee attacks ignore 10% of the target's Defense.
  - **Ogre's Club of Havoc**: creatures of level 4 or higher have a 10% chance
    of double damage with each melee attack.
  - **Sword of Hellfire**: +10 Attack; Fire spells have +15% damage.
  - **Red Dragon Flame Tongue**: Dragons have +15% melee damage.
  - **Shield of the Dwarven Lords**: +15% Melee Resistance for creatures that Defend.
  - **Shield of the Yawning Dead**: Undead have +10% Melee and Ranged Resistance.
  - **Buckler of the Gnoll King**: creatures of levels 1 to 3 have +10% Melee Resistance.
  - **Shield of the Damned**: +5% Melee Resistance; enemy creatures have -1 Morale.
  - **Sentinel's Shield**: +10% Melee and Ranged Resistance; the hero loses 10%
    of their own Attack. The text states the points this hero loses.
  - **Lion's Shield of Courage**: +2 Morale and +10% Melee Resistance.
  - **Crown of the Supreme Magi**: 20 extra Mana at the start of every battle.
  - **Thunder Helmet**: Air spells have +15% damage; +10% of the hero's own Knowledge.
  - **Crown of Dragontooth**: +15% of the hero's own Spell Power and Knowledge.
  - **Breastplate of Petrified Wood**: shooters have +10% Ranged Resistance.
  - **Rib Cage**: Undead have +10% Health.
  - **Scales of the Greater Basilisk**: creatures of level 4 or higher have
    +10% Melee Resistance and cannot be petrified.
  - **Tunic of the Cyclops King**: +20 Siege, as much as one rank of War Machines.
  - **Breastplate of Brimstone**: your creatures take 40% less damage from Fire
    spells, also from your own.
  - **Titan's Cuirass**: +15% of the hero's own Defense and +10% Health for
    creatures of level 7; the hero loses 10% of their own Knowledge.
  - **Dragon Scale Armor**: 25% less damage from Fire, Frost, Air and Earth spells.
  - **Sandals of the Saint**: +20 land Movement; Good and Neutral creatures
    serve together without a Morale penalty.
  - **Dragonbone Greaves**: Dragons have +2 Speed.
  - **Dragon Wing Tabard**: flying creatures have +1 Speed and +1 Initiative.
  - **Necklace of Dragonteeth**: the magical damage of the hero and the army
    ignores 10 points of Magic Resistance.
  - **Spyglass**: 3 more tiles of vision instead of 1.
  - **Bow of Elven Cherrywood**: creatures of levels 1 to 3 have +10% ranged damage.
  - **Bowstring of the Unicorn's Mane**: shooters have +2 Initiative.
  - **Angel Feather Arrows**: ranged attacks ignore 20% of the target's Defense.
    The three archery items no longer need the Archery Skill.
  - **Collar of Conjuring**: helpful spells last 1 round longer. **Ring of
    Conjuring**: harmful spells last 1 round longer.
  - **Orbs** of the Firmament, Silt, Tempestuous Fire and Driving Rain: 20%
    more damage with spells of their element instead of 25%.
  - **Spirit of Oppression**: all creatures in battle have -3 Morale.
  - **Cape of Velocity**: +1 Speed and +2 Initiative.
  - **Boots of Speed**: +30 land Movement. **Equestrian's Gloves**: +20.
  - **Pendant of Dispassion** stops Confusion as well as Berserk, **Pendant of
    Second Sight** Forgetfulness as well as Blind, and **Pendant of Holiness**
    Sorrow as well as Curse. **Pendant of Negativity** halves the damage of
    all Air spells instead of stopping two of them.
  - **Statesman's Medal**: surrendering costs 30% less. **Ambassador's Sash**:
    the army looks 25% stronger to neutral creatures, which then flee or join
    more often.
  - **Inexhaustible Cart of Ore**: 2 Ore each day and +10 Siege.
  - **Tomes** now follow the Magic Schools: Havoc, Sorcery, Light and Nature.
    A Tome lets the hero cast every spell that their rank in the School allows.
  - **Armageddon's Blade**: +15 Spell Power, with Armageddon and the immunity
    to it. **Angelic Alliance**: battles start with Bless for 3 rounds.
    **Statue of Legion**: +25% growth. **Wizard's Well**: 50% of the maximum
    Mana each day.
  - **Titan's Gladius**: +15% of the hero's own Attack, -10% of their own
    Defense, and 10 points more damage with Charge! **Targ of the Rampaging
    Ogre**: +5% Melee Resistance and 10 points more damage with Riposte!
  - **Helmets for one School**: the hero casts its spells with more Spell
    Power. Alabaster Unicorn: Light +5. Skull Helmet: Shadow +5. Helm of
    Chaos: Chaos +10. Hellstorm Helmet: Havoc +15. Helm of Heavenly
    Enlightenment: Light +20, with Bless and Cure at Basic rank.
  - **Celestial Necklace of Bliss**: Light spells cost 25% less Mana.
    **Sword of Judgement**: +20% damage against Undead and Inferno creatures
    and +10 Spell Power for Light spells.
  - **Dragon Scale Shield**: +5% Magic Resistance; Dragons take half the
    damage of hero spells of levels 1 and 2. **Power of the Dragon Father**:
    all creatures take half the damage of hero spells of levels 1 to 3;
    Dragons have +3 Attack, Defense and Speed.
  - **Speculum**: 2 more tiles of vision; the enemy hero's spells of level 1
    cost 2 more Mana.
  - **Amulet of the Undertaker**: Gold for fallen enemies after a victory.
    **Vampire's Cowl**: Undead that do not shoot heal by 10% of the damage
    they deal. **Dead Man's Boots**: +10 land Movement, +30 with only Undead
    in the army. These three no longer add to Necromancy.
  - **Diplomat's Ring**: the Diplomacy threshold is 10 points higher, even
    without the Skill.
  - **Cape of Conjuring**: the first spell with a duration lasts 2 rounds
    longer. **Pendant of Total Recall**: the first spell cast a second time in
    a battle is free. **Ring of the Magi**: Magic Resistance shortens the
    hero's spells half as much.
  - **Recanter's Cloak**, the **Orb of Inhibition**, the **Orb of
    Vulnerability** and the **Hourglass of the Evil Hour** still act on both
    sides but no longer switch anything off: great spells once each, dearer
    and weaker spells, half the Magic Resistance, and Luck that runs out.
  - **Diplomat's Suit** and **Mired in Neutrality**, two new Minor artifacts:
    passage past one neutral army each week, and Morale, Luck and Resistance
    for Neutral creatures.
  - **Ironfist of the Ogre**, a new Minor artifact for the right hand:
    Stronghold creatures deal +10% damage.
- **Nineteen of these artifacts have a new price** that fits their new effect.
- **The creature window lists what each artifact does for the creature,** one
  card for each item, with its picture. Items of the enemy appear as well
  where they act on the creature.

## 0.96.0-beta.2 — Released 2026-12-25

A New Knight and Shorter Waits

**Saves from 0.94.x, 0.95.0, 0.96.0-beta.1 and Beta 23 to Beta 26 load.**
0.96.0-beta.2 writes save format 1216, the same as 0.96.0-beta.1, and accepts
format 1209 and later. A game saved in it does not open in 0.95.0 or earlier
versions.

### Heroes

- **Lady Hortenilla takes the place of Sir Mullich.** She is a Knight with Basic
  Consecrated Arms, Basic Discipline and the Inspirational Leader perk. Her
  specialty, Always in a hurry, gives all her creatures +1 Speed, and +1 more at
  every 8th hero level. In an older save she replaces him too.

### Computer players

- **Computer players assemble combined artifacts.** A computer hero who holds
  all parts, or meets a hero with the rest, puts them together and wears them.
- **Computer turns are shorter.** Route searches stop once they know enough
  and skip steps that cannot improve a way; in a long measured game the
  average computer turn fell from about 100 to about 95 milliseconds.
- **A new day starts sooner.** The pause between the last turn of a day and the
  next day fell from about 0.3 to about 0.1 seconds in the same game.

### Leadership

- **The Unlimited mode is named Off again.** The modes are Off, Soft and Hard;
  the rules are unchanged.

### Hero window

- **The fifth miscellaneous slot is visible again.** It always worked, but an
  empty one had no frame in the hero window and the exchange window.
- **Long hero names are shown whole.** A name that is too wide for the large
  letters uses smaller ones instead of losing its end.

### Creature window

- **Initiative outside battle is the one of the battle.** Points from Skills
  and perks, such as Sylvan Tactics and Animal Instinct, are included.
- **The elemental Orbs no longer add an empty card to every creature.**
  Creatures that cast a spell of the element, such as the Faerie Dragon, have
  a card with the bonus.

## 0.96.0-beta.1 — Released 2026-12-25

Outfits and Sharper Rivals

**Saves from 0.94.x, 0.95.0 and Beta 23 to Beta 26 load.** 0.96.0-beta.1 writes
save format 1216 and accepts format 1209 and later. A game saved in it does
not open in 0.95.0 or earlier versions.

### Artifacts

- **Quiet Eye of the Dragon** gives +5 Attack and +5 Defense, like the other
  artifacts of the new scale.
- **The three Pendants guard spells that exist.** Pendant of Life protects from
  Plague and Life Drain, Pendant of Free Will from Puppet Master and Polymorph.
  Pendant of Death makes your Undead immune to Holy Wrath and reduces the
  magical Fire damage they take by 25%.
- **Armor of the Damned** opens every battle with Slow, Curse, Misfortune and
  Frailty on all enemies for 3 rounds.
- **The Necromancy artifacts work again.** Amulet of the Undertaker, Vampire's
  Cowl and Dead Man's Boots raise 5, 10 and 15 percentage points more
  Skeletons, at most 15 together. The assembled Cloak of the Undead King
  raises 25, and lets a hero without Necromancy raise as at Basic rank.
- **Bird of Perception, Stoic Watchman and Emblem of Cognizance** teach your
  hero the highest spell a defeated hero cast: up to level 2, up to level 3,
  or of any level.
- **Movement from items follows the rule of Mana.** Taking off an item costs
  the Movement it is giving the hero now, also after boarding, landing or a
  refill during the day. Putting it back helps from the next morning. The
  status bar shows the Movement or Mana you would lose before you take an
  item off.
- **An item that improves vision counts from the next day,** so one Spyglass
  no longer serves several heroes in a day. The status bar says when an
  item's effect on the map begins tomorrow.
- **Putting on boots late in the day no longer changes how far newly received
  troops have marched.**
- **An item that grants a way to travel serves one hero a day.** Flight, water
  walking, free boarding and protection from whirlpools work at once for the
  first hero who wears the item that day, and for another hero from the next
  morning. The status bar names the hero it serves.
- **Every hero has two outfits.** Each is a complete set of worn items, kept in
  its places. A switch swaps one for the other at once; what comes off goes to
  the backpack and costs the Movement and Mana it would cost by hand. An item
  the hero no longer has leaves its place empty, and the game tells you.
- **The costumes on the number keys** now say which items are missing, and put
  assembled items on correctly.
- **Combinations are always offered in the same order.** When an item can become
  part of several combined artifacts, the game no longer asks about them in a
  different order from one start to the next.

### Leadership

- **With Hard Leadership, creatures over a stack's limit wait outside the
  battle.** Only as many as the hero can command take the field; the rest
  rejoin the army after a victory. They are lost with a defeat or a retreat
  and kept in a surrender, whose price counts them. A gold badge on the stack
  shows how many fight.
- **The Leadership modes are named Unlimited, Soft and Hard again.** Restrained
  is Soft and Capped is Hard. The rules are unchanged.

### Creatures

- **Guards on random maps match the real strength of their creatures.** Griffins,
  Magi and the eight elementals of Air, Water, Fire and Earth became much
  stronger in New Horizons, but the map generator still counted them as they were
  before. A post now holds about 25 Griffins where it held about 45, and these
  creatures no longer guard small treasures. Genies became weaker, so their
  guards are more numerous.
- **Creatures inside Pandora's Boxes and offered by Seer Huts** follow the same
  correction on new random maps: fewer Griffins, Magi and elementals, more
  Genies.
- **The strength shown for a guard, and its decision to join you, use the same
  corrected figures,** also in games you have already started. Guards already on a
  map keep their numbers.

### Interface

- **Only the golden arrow opens a waiting choice.** Clicking the rest of a
  hero's portrait selects the hero, as before.
- **NH Options has a footer.** "Use as default" and "Restore defaults" sit
  below the match rules, and March explains what switching it off does.
- **A button in the hero window switches outfits,** next to Dismiss, or press X.
  It shows I or II, the outfit worn now, and works on your own turn.
- **The launcher shows an installed update's picture at once.**
- **The hero window's status bar reads properly.** Pointing at Leadership, Mana,
  Movement or a perk shows one line; the right click has the full explanation.
- **A dwelling with several kinds of creatures shows the right number of each**
  in its right-click window. It showed the first number for all of them.

### Towns

- **A Necropolis that nobody owns no longer hides the land around it.** Its Cover
  of Darkness used to darken the map for every player each day.

### Computer players

- **Turns are a little faster.** Computer players repeat fewer route searches
  within a turn.
- **Computer players count only the creatures that fight.** Troops over a
  Hard Leadership limit no longer make a computer hero feel stronger.
- **Computer players watch the shore.** They now see that an army at sea can
  strike a hero on the coast, and that a hero on the coast can strike a boat, so
  they lose far fewer armies on maps with a lot of water.
- **Besiegers no longer wait in front of the towers.** Troops that cannot reach
  a defender yet move up to the gate or the breach.
- **Computer players judge guards better.** They weigh what a creature can do
  in a fight and how strong a town's walls are, and avoid fights that could cost
  them the whole army.

## 0.95.0 — Released 2026-12-23

The AI Update

0.95.0 is a Stable release. It brings the changes of 0.95.0-beta.1, listed in
the next entry, to the Stable track.

**Saves from 0.94.x and from Beta 23 to Beta 26 load.** 0.95.0 writes save
format 1214 and accepts format 1209 and later. A game saved in it does not
open in 0.94.3 or earlier versions.

## 0.95.0-beta.1 — Released 2026-12-23

The AI Update

**Saves from 0.94.x and from Beta 23 to Beta 26 load.** 0.95.0-beta.1 writes save
format 1214 and accepts format 1209 and later. A game saved in it does not
open in 0.94.3 or earlier versions.

### Crashes fixed

- **A second caravan no longer crashes the game when it empties a garrison with undead.**
  After one caravan had left a town whose garrison held undead troops, a later
  caravan that took the last of them stopped the game with an error. Troops that
  joined such a garrison after a caravan could also lose the undead morale
  penalty. 0.94.3 has this fault too.
- **Vanguard no longer crashes a battle in a later round.** When a hero's
  Vanguard lasted two or three rounds and that side then used another Order,
  such as Charge or Hold the Line, the battle could stop with an error as soon
  as a stack acted on it. This could happen to you or to a computer player, and
  0.94.3 has this fault too.
- **One cause of the game closing right after a load is removed.** When
  memory for pictures ran short, the game could free pictures while the screen
  of the loaded game was still being built from them. A quickload was the
  likeliest place to meet it. 0.94.3 has this fault too.

### Computer players on the map

- **They open stronger and grow faster.** They hire more heroes in the first
  weeks, build up one leading hero, and take neutral towns and mines earlier.
  Saving for a hall no longer keeps them from buying troops they need. Their
  heroes seek out guards they can beat safely, visit Learning Stones, Arenas,
  windmills and similar places they used to pass by, and keep away from
  elementals that would beat them.
- **They gather their troops into real armies.** Heroes that only collect and
  scout leave their troops in the nearest town, and caravans bring them to the
  leading hero or to a threatened town. When no hero finds anything to do, the
  weaker armies hand their troops to the strongest one instead of standing
  still. A hero in a town swaps weak stacks for the best troops waiting there
  and has older creatures upgraded. They judge a guard by what lies behind it
  and gather enough troops to beat it. Once the towns hold enough, a second
  hero leads an army of its own.
- **They watch your armies and choose their wars.** A computer hero no longer
  ends its turn within reach of a visible army that would beat it when it can
  get away, shelter in a town or join another army. A threatened town calls a
  defender and buys troops first. They attack the town of a weak neighbour or a
  hero that threatens their own, and flee from a battle they cannot win.
- **They use their towns, artifacts and markets.** Heroes visit the town
  buildings that train them, learn new guild spells, and hand the better
  artifacts to the leading hero. When a building is held up only by wood, ore or
  another resource, they buy what is missing at the same rates you get. They no
  longer walk back to a Keymaster's Tent they have already visited.
- **They make their level-up choices at the start of their turn.** When a
  computer hero gained a level and another player attacked at that moment, its
  choice was refused and made again after the battle, and its next move or the
  end of its turn could be refused as well. A level no longer holds up anything.
- **They build boats.** When land or a town lies across the water, they order a
  boat at a shipyard, sail there and pick up what floats by. They fight for a
  guarded shipyard when it opens the sea.
- **They are better, not finished.** Computer players are still weak on maps
  with a lot of water and on maps with many players.
- **Their turns are faster through less logging.** The game log no longer records
  every command and every step of the computer players, which took about a fifth
  of their turn and filled the log with tens of megabytes per game. Reports and
  crash records keep everything they had. If you are asked for a detailed log,
  "Detailed log" in the Bug Reporting guide
  (`docs/players/Bug_Reporting_Guidelines.md`) shows the lines to add to
  `settings.json`.

### Computer players in battle

- **Computer heroes use their whole spellbook.** They ignored about half of the
  spells they knew, among them Confusion, Entangle, Life Drain, Vengeful Vines,
  Poison, Regeneration, Blink, Sanctuary and Summon Living Armor. They now weigh
  every combat spell except Earthquake. They also price a summoned stack by what
  it will do in the rest of the battle, so Summon Trolls no longer comes before
  almost everything else.
- **Computer heroes choose Orders by what the Order would do.** Charge counts the
  stacks that can really charge, Brace the enemies about to run in, and Feint,
  which they never issued, the answers their attacks will draw. An Order that
  would help nobody is no longer given.
- **Computer heroes with Tactics arrange their whole line.** They used to move one
  stack. Now shooters stand back behind other troops, fast troops stand forward
  and slow ones guard the shooters.

### Before and during battle

- **See a neutral army before you fight it.** When your hero is about to fight
  a neutral army on the adventure map, a window shows its stacks with their exact
  numbers beside your own army. You can **Attack** and fight yourself, use
  **Quick Combat**, or **Retreat**: the hero stops before the fight and spends no
  Movement on it. If you do not like the result of the quick combat, replay it
  and fight yourself. The army may still offer to join you, or flee, after you
  choose to fight. Turn the window off with "Ask Before Attacking" in the
  adventure options. "Show Grid" moved to the bottom left of that page.
- **A neutral army you have faced shows its real numbers.** Once that window has
  shown you an army, even if you retreated, the status bar and the right-click
  text on the map name its current numbers instead of "Several" or "Pack". Only
  you see them, not the other players, and saved games remember it.
- **Escape accepts a battle result instead of replaying the battle.** When the
  result of a quick combat offered a replay, Escape started it. Now Escape and
  Enter both accept the result, and R starts the replay. You can change the key
  in the key bindings. A replayed battle also keeps its battlefield; it could
  show another background than the first attempt.
- **Every Order has its own look and sound in battle.** Charge, Focus Fire,
  Riposte, Hold the Line, Brace, Feint, Vanguard and Second Wind used to borrow
  the effects of spells such as Haste and Shield, so an Order could be mistaken
  for a spell. Each now has a new animation and a new sound that nothing else
  uses. Feint no longer makes your creatures play their Defend movement. Charge
  and Feint face the enemy from either side of the field.
  The sounds are edited from recordings released under CC0 1.0. Thanks to
  roemergruft for "Viking Horn in D", heard in Second Wind.
- **Devour works when several stacks died on the same spot.** The Gnolls could
  be refused the corpse they aimed at when another one lay on the same hex,
  and a computer player's Gnolls then lost their action.
- **A Wyvern stack too small to breed now says so.** Oviposition hatches at most
  half the stack's starting number per battle, rounded down, so a single Wyvern
  never hatches any. Its card now tells you that, and the Skill, perk and
  ability descriptions state the limit. The rule itself is unchanged.

### Hero levels and Leadership

- **You can put off a level-up choice.** A new level gives its attribute points at
  once. The window for the Skill or perk still opens by itself, as soon as it is
  your turn and nothing else is going on. Escape or Cancel closes it without
  choosing. The choice then waits on the hero, and the window does not come back
  by itself for that level. You can end the turn, fight, save and load
  meanwhile. The offers of a level stay the same whenever you open them, and a
  Connoisseur reroll stays used. The choices of a Mastery, a Command improvement
  and a commander's level wait in the same way.
- **A golden arrow marks a hero with waiting choices.** It stands on the hero's
  portrait in the hero list on the map, the hero window and the kingdom
  overview, with the number of choices that wait. Click the portrait to make the
  oldest one.
- **Several levels at once give all their attribute points first.** Their choices
  then follow one after another, the oldest level first.
- **Five Skills no longer give a chance of a bonus attribute point at level-up.**
  Offense and Archery (Attack), Armorer (Defense), Spellcraft (Spell Power) and
  Wisdom (Knowledge) had a 10%, 20% or 30% chance by rank. In new games a level
  gives only the hero's fixed growth. A game you have already started keeps the
  old chance.
- **Leadership is explained with one word per idea.** The hero and exchange
  windows show one Leadership number that already includes the hero's Authority
  rank, and its help says how much of it comes from Authority. Authority's ranks
  and perks simply say how much Leadership they add. The creature window shows
  the Leadership for that stack, and under Restrained Leadership its full-strength
  capacity and how many creatures it fights as. No limit or damage changes.
- **A hero who cannot lead a town's garrison can still be given part of it.**
  With Capped Leadership, moving a visiting hero into the garrison was refused
  when the town's troops were more than the hero can lead. The army window
  opens now, as it already did when there were not enough slots.

### Spells, Skills and heroes

- **Casting Focus Magic again refills its Magic Shots.** A second cast on the
  same stack cost full Mana and gave back none of the shots already used. Now
  the stack has the full number of your rank again. It never goes above it.
- **Arcane Arsenal and Cyra's Arcane Aim work again.** Since Focus Magic changed
  to Magic Shots, both did nothing. Arcane Arsenal now makes your Focus Magic
  grant 4 more Ranged Attack. Cyra's grants 2 more, 3 from hero level 11 and 4
  from level 21. The two add up. A game saved earlier keeps its old perk rules,
  so Arcane Arsenal works only in new games; Cyra's works in both.
- **Overwhelming Formula belongs to the spells you cast.** A Fire Wall, a Land
  Mine, a Plague or a Soul Chain could use up the perk's once-per-battle bonus
  without gaining anything from it. Now only a spell cast directly at the enemy
  uses it and has it, and the damage preview shows it, which it did not before.
- **The spellbook shows what these spells really do.** Summon Living Armor and
  Phantom Army showed half the Health and Integrity they give, because the
  doubled Health of summoned creatures was left out. Focus Magic showed the
  numbers of its old version instead of the Magic Shots and Ranged Attack of
  your rank, and Forced Recall showed no effect line. The spells themselves
  are unchanged.
- **Runic Endurance returns its full share and respects immunity.** The damage
  returned now grows with the same bonuses as the spell itself, such as
  Elemental Conduit. A stack that is immune to the spell, or protected from it
  by Spell Grounding, takes none of it.
- **Mirror Scales and Storm of Daggers.** With one target chosen, the preview
  said the scales would turn the Storm, and they never did. The preview is
  right now, and the card says that area spells and Storm of Daggers are never
  turned. Computer heroes made the same mistake.
- **Geon no longer learns faster than his card says.** He kept the experience
  bonus of his former specialty beside Mindtap.

### Windows and keys

- **Escape closes the windows that ignored it.** The hero exchange, garrison,
  Hill Fort, University and House of Wisdom windows closed only with Enter or
  the mouse. So did the statistics, battle log, key bindings and stack
  experience windows, the battle result when it has only an OK button, and the
  drop-down lists and the town, hero and bonus choices in the lobby. Windows
  that need an answer, such as a treasure chest, still wait for one.
- **Escape discards the handicap changes in the lobby.** It used to apply them.
  Enter or the button applies them, as before.
- **A bug report you have started is not lost by accident.** Escape or Cancel
  now asks before it discards text you typed. An untouched form closes at once.
- **The Temporal Field window shows its buttons.** Their frames were missing.

### Crash and bug reports

- **A crash report now says where the game crashed.** The game records the
  kind of fault, the place in the program and the calls that led there, on
  Windows and on Linux. The report's title is written from that, for example
  "Crash: access violation in new-horizons.exe+0x1a2b3c after quickload".
- **Reports keep the useful lines of the log.** Before, any line with a file
  path or the word "player" was removed whole, and only the end of the log was
  sent. Now your account name and personal folders are replaced inside the
  line and the rest stays; every error and warning of the session is kept,
  with the last moments in full; and the report says how many lines it left
  out. Passwords, tokens, addresses and chat are still removed. You still
  review the text before anything is shared.
- **Reports describe the game you were playing.** Map and size, date, the New
  Horizons options in force, screen size, whether a battle was open and your
  last few actions are added. **Details** in the report window shows them.
- **The report window tells you which files help.** After a crash, **Details**
  shows where the crash dump and the save you loaded are, and how to attach
  them on GitHub. The game uploads nothing by itself.

### Launcher

- **The newest launcher you have installed is the one that opens.** Until now
  the launcher only moved on to updates of the track your package came from,
  so a Beta package kept an older window after a newer Stable was installed,
  and a Stable package did the same with a newer Beta. Both tracks count now.
  The window still opens on the track you last played, and each track keeps
  its own installed version. An existing installation gains this with the next
  update of its own track.
- **No dark line over the launcher artwork.** On Windows a thin vertical line
  crossed the picture where its left shade ends.

## 0.94.3 — Released 2026-12-21

- **Parasitism is visible and hatches flies in ordinary fights.** An
  infested stack shows *Infested* on its creature card: which flies infest
  it, how many stacks of three, how much of the next fly has gathered and
  Leeching Parasites' bleed. The battle log says when a hit infests a stack
  and when a fourth fly stack is refused. The infested dead now give 30% of
  their Health per infesting stack (was 10%), and the creatures the
  infesting hit itself kills count.
- **Cannibalism is an action.** On their turn Gnolls can devour the corpse
  of an organic stack, friend or foe, next to them or after walking next
  to it (the move provokes attacks of opportunity as usual). They regain
  30% of the dead stack's Health, 45% with Frenzied Appetite: first the top
  Gnoll's wounds, then fallen Gnolls, never above their starting number.
  The corpse is consumed, so it cannot be devoured, raised or resurrected
  again. Hovering a corpse shows what devouring it restores. The passive
  feast at the next activation is gone. An eaten corpse cannot be raised after
  the battle either, though Survival of the Fittest still counts your own eaten
  creatures, and flies brooding in an eaten corpse still hatch. The battle log
  shows one Cannibalism line per meal, and the combat AI devours the corpse
  worth the most.
- Wyverns with a clutch about to hatch show it on their creature cards. In
  battle, Caudal Autotomy's card says whether the tail is ready or used,
  Oviposition's how many Wyverns have hatched of the battle's limit, and
  Cannibalism's how much Health the Gnolls can still regain.
- **The hero exchange window shows both heroes in full.** On screens of
  1216×714 or larger it lays out each hero as the hero window does: primary
  skills with their growth, specialty, experience, Morale and Luck, the
  Leadership, Mana, Movement, Vision, Siege and Supply readouts, skills with
  their learned perks, equipment, backpack and army. A column between them
  swaps or moves troops, equipped artifacts, all artifacts or backpacks in
  one click. Smaller screens keep the original window.
- The battle Orders window is a framed dialog with recessed Order cards. On
  the battle bar, the old console divider no longer shows around the Orders
  button, and the button's top edge no longer has a stray gold speck. The
  active Order is marked by its card's gold frame alone.
- **The combat AI counts every attack of opportunity on its way.** It used to
  price only the strike drawn by leaving its starting hex, so it often walked
  through an enemy's reach to attack from the far side. It now subtracts each
  blow it would draw along the path, stops an advance before a costly step,
  and a shooter held in melee steps away when it can reach a hex no enemy can
  close on again and still fire next turn.
- **Capped Leadership is the default for new games** (it was Restrained).
  Saved games keep the mode they were started with.
- The Leadership modes have new names: Off is now **Unlimited**, Soft is
  **Restrained** and Hard is **Capped**. The rules are unchanged.
- The NH Options tab of the New Game screen has a **Restore defaults** button
  that sets every NH option back to the game's default.
- The ability cards of Hazardous Beasts open with a short line that fits the
  card; right-click shows the whole text.
- Fortress's Tent, the Witch's Hut, is renamed **Mire Coven Lodge**, so it is
  no longer confused with the adventure-map Witch Hut. Its effects are unchanged.
- **The launcher has a new look.** It opens on the release artwork with the
  title and status over it. Below are a large gold Play button with What's new
  and Original game files, and the version track with the update buttons. On
  Linux, when an update is found, the launcher shows that release's artwork.
- New Horizons has a Discord server. The launcher's **Discord** link, beside
  What's new, opens the invitation in your browser.

## 0.94.2 — Released 2026-12-21

0.94.2 writes save format 1212. Saves from 0.94.1 (format 1211) load: a
started game takes the new Fortress Skill on load, refunds Bulwark of the
Mire perks so their tiers are offered again, and turns Vanish into Permanent
Shadow.

- **Handling of Hazardous Beasts replaces Bulwark of the Mire** as the
  Fortress Skill. Each rank teaches Fortress creatures abilities, shown on
  their creature cards:
  - Basic. *Cannibalism*: organic creatures that die next to Gnolls feed
    them 15% of their Health; at the Gnolls' next activation it heals them
    and brings back fallen Gnolls, up to their starting number. *Caudal
    Autotomy*: once per battle, a Lizardman stack's first move that would
    provoke attacks of opportunity provokes none. *Parasitism*: a damaging
    melee hit by Serpent or Dragon Flies infests an organic enemy (at most
    three fly stacks per host; Cure removes it). When infested creatures
    die, 10% of their Health per infesting stack becomes flies that hatch
    beside them at the next activation, into one brood stack per side that
    leaves after the battle and does not infest.
  - Advanced. *Living Stone*: when a Basilisk's petrification takes hold,
    part of the petrified stack dies at once: 8 Health per Basilisk, in
    whole creatures, at most a fifth of the stack and never all of it.
    *Death Incarnate*: each creature a Gorgon's death stare kills gives the
    stack +2% damage for the battle, up to +40%. *Oviposition*: when
    Wyverns Hold, a tenth of the stack (at least one) hatches beside them
    at their next activation, up to half their starting number per battle;
    the hatchlings stay for the battle only and do not lay.
  - Expert. *Immortal Flesh*: after each instance of damage the topmost
    surviving Hydra heals to full, regaining at most what that damage took;
    fallen Hydras stay dead, so only damage that kills makes progress. A dark-green drain-style glow shows it.
- **Its perks.** Basic: Domestication (Fortress creatures cost 10% less
  Gold, counted over everything recruited, so one at a time costs what a
  batch does; it adds to Conscription), Healthy Specimens (+10% Health,
  rounded up), Animal Instinct (+2 Initiative) and Natural Venom (poison
  your creatures inflict is 25% stronger; Wyvern venom 12 / 37). Advanced:
  Frenzied Appetite (Cannibalism 22.5%), Leeching Parasites (the infested
  lose 1 Health per infesting fly at each activation, at most 10%), Lethal
  Secretions (Living Stone kills 25% more) and Prolific Brood (Oviposition
  15%, up to three quarters). Expert: Patient Stalkers (Fortress creatures
  that Defend after moving Hold instead) and Survival of the Fittest (after
  a victory a fifth of each Fortress type's fallen return, rounded down per
  type).
- **Fortress heroes.** Bron starts with Healthy Specimens and Broghild with
  Natural Venom. Merist's Hydras have Immortal Flesh from Advanced, and
  Hydra Keeper's healing goes into bringing fallen Hydras back. Tazar's
  Holdout gives Holding stacks 5% Melee and Ranged Resistance, +1% per 4
  levels, up to 10%. The Witch's Hut treats Immortal Flesh as
  Regeneration; the Regeneration spell can still be cast on such Hydras.
- **Shroud of Nighon.** Permanent Shadow replaces Vanish: Dungeon creatures
  in the hero's army never provoke attacks of opportunity. Encircled Doom's
  text now says plainly how the sides around the target count.
- **The combat AI** counts only the kills when it attacks a Hydra with
  Immortal Flesh, sends flies at fresh organic hosts, and lets unthreatened
  Wyverns Hold to lay.

- **The launcher remembers your track.** It opens on the track, Stable or
  Beta, that you last pressed Play on, as long as that track is installed.
  Selecting a track without playing changes nothing; with nothing remembered
  it opens on the download's own track as before.
- **Medusae gazing through the Umbral Obelisk no longer draw a pale line to
  the target.** The shot's timing is unchanged.

## 0.94.1 — Released 2026-12-20

0.94.1 is a Stable update of 0.94.0. It keeps save format 1211, so 0.94.0
saves and saves from Beta 23 to Beta 26 load.

- **Firing marks replace the range outlines.** Each hex the active shooter
  could shoot at is outlined in colour: green for a full-strength shot,
  yellow for a reduced one, grey where no shot is possible. Each colour reads
  the same on the darkened movement area and on open ground. The marks come
  from the shot rules themselves, so Range, the distance penalty, walls, an
  adjacent target, engagement and perks such as Point-Blank Shot all count.
  Pointing at a hex the shooter can move to shows the marks from there, since
  it may still shoot after the move. Pointing at another shooter, yours or
  the enemy's, shows what it can shoot from where it stands. The dashed red
  outlines for attacks of opportunity are unchanged.
- **Two battle options for the overlays.** Show firing range (which replaces
  the old Show range limits for shooters option) and Show attacks of
  opportunity turn the firing marks and the dashed red outlines on or off
  separately. Both are on by default and change no rule.
- **Range is a creature statistic.** The creature window and the wiki show
  a Range row below Shots instead of a Range ability card. `8/4` means the
  creature shoots up to 8 hexes away and at full strength up to 4; a single
  number means no distance penalty anywhere within Range; `-` means no
  ranged attack. In battle the row includes hero, perk and spell effects.
- **Priestess and Archpriestess sound like Monks when they shoot.** The
  Priestess uses the Monk's shot sound and the Archpriestess the Zealot's.

## 0.94.0 — Released 2026-12-20

0.94.0 is a Stable release. It promotes the whole beta series since 0.92.8
to Stable: 0.93.0 Beta, 0.93.1 Beta and 0.94.0-beta.1 to 0.94.0-beta.26,
described in the entries below, together with the fixes listed here.

**Saves from 0.92.x cannot be loaded; start a new game.** 0.94.0 writes save
format 1211 and accepts format 1209 and later. Stable 0.92.8 wrote format 1164,
so its saves are refused, without conversion. Saves from Beta 23 to Beta 26 load;
saves from Beta 22 and earlier do not.

- **Red Plasma Elementals everywhere.** The red Plasma Elemental artwork now
  ships in the art pack, so it shows on every platform whatever the colors in
  the original game files.
- **After a move, only legal actions are offered.** When a unit has moved and
  keeps its activation, only its remaining actions are shaded and clickable: a
  second move or a walk-and-attack is no longer offered.
- **Range and threat outlines.** The active shooter's full-damage hexes are
  outlined in green and its half-damage hexes in yellow. Hexes where leaving
  draws an attack of opportunity are outlined in dashed red. The outlines are
  two pixels wide and hidden while a spell, ability, Order or tactics target is
  chosen.
- **Priestess and Archpriestess raise the sword to shoot.**
- **Mutated Brood text corrected.** Ajit's specialty now describes the Beta 26
  rule: his Beholders fly and shoot at Range 2.
- **Warden in biographies.** Inherited hero biographies say Warden where they
  said Ranger.

## 0.94.0-beta.26 — Released 2026-12-19

**Beta 23, Beta 24, and Beta 25 saves load.** Beta 26 writes save format 1211 while keeping minimum accepted save format 1209. Saves from Beta 22 and earlier still cannot be loaded.

- **Unified activation and Holding.** Wait is available only before moving. Otherwise a unit may move up to its full Speed and then take one closing action (attack, shoot, activated ability, or Defend). A move with no other closing action ends automatically in basic Defend (+20% Defense, min +1). Defending without moving is **Holding**, which activates hold-your-ground Skills, perks and specialties (Battlecraft Defend, Pavise, Bastion, Unyielding, Hold Fast, Pre-emptive Strike, Bulwark of the Mire and its perks, Holdout, Stone Sentinel) and displays the new Holding button icon and turn-queue badge. Good Morale still rolls after a move that ends in basic Defend, not after Holding or Wait.
- **Universal Range and half-Range distance.** Every shooter now has a hard numeric Range (5–14 hexes; Priestess/Archpriestess 3, Wisp/Greater Wisp 6, Ajit's Beholders 2; arrow towers still cover the whole battlefield). Shots deal full damage within `ceil(Range / 2)` and half damage from there out to Range (Magic Shot follows the same rule). Intact castle walls halve shots from outside and never stack with distance below half damage. Effects that remove distance penalties grant full damage out to full Range. Marksmen and Grand Elves fire their second shot only if they did not move that activation. `LONG_REACH` is retired: Wisps and Greater Wisps are Range 6 shooters, and Ajit's Mutated Brood Beholders keep their shot at Range 2 while gaining Flying.
- **Focus Magic and Superior Magic Shot.** Focus Magic grants +6/8/10 Ranged Attack by rank, 3/4/5 ordinary ammo (refilled by Ammo Cart), Range 6 if the target has none, and Magic Shot. Casting Focus Magic on a unit that already has Magic Shot upgrades it to **Superior Magic Shot** (+15% Magic Penetration; all-magic-immune units still take half damage).
- **Priestess and Archpriestess.** Pegasi and Silver Pegasi are renamed **Priestess** and **Archpriestess**, becoming Range 3 Magic Shot flyers with strong Melee Attack and their new green-yellow energy bolt projectile.
- **Attacks of Opportunity.** Any living unit able to fight in melee — including shooters using Melee Attack — threatens adjacent hexes. Leaving a threatened hex (including stepping around the same enemy or flyer take-off) during travel (voluntary moves, Force Arrow pushes, Implosion pulls including own units, Confusion wander, Berserk) provokes 1 automatic melee strike per unit per round (separate from retaliations; Dendroids root and stop the mover). Vanish-and-reappear effects (Teleport, Blink, Forced Recall, Devil movement, Shadow Apothecary relocation, automatic returns) do not provoke.
- **Opportunity exceptions and perk updates.** Wisps, Devils, Harpy Hags, Fire Dragon Flies, and Wraiths/Ghosts do not provoke. Griffins (2), Cerberi (3), Royal Griffins (unlimited), and Hydras/Chaos Hydras (unlimited) gain extra opportunity strikes per round. **Skirmisher** (Archery) now exempts your shooters from attacks of opportunity. **Veiled Movement** (Shroud of Malassa) now exempts from attacks of opportunity and Overwatch only on moves passing through an occupied hex. **Opportunist** (Luck) is renamed **Lucky Break**.

## 0.94.0-beta.25

Released 2026-12-18.

**Beta 23 and Beta 24 saves load.** Beta 25 writes and reads save format 1209,
like Beta 23 and Beta 24. Saves from Beta 22 and earlier still cannot be loaded.

- **Burn Away needs a hit.** Xarfax's Fireball no longer strips buffs from an
  enemy immune to its Fire damage, such as Efreets.
- **Frost Mantle needs a hit too.** A melee attacker immune to Water damage
  takes no cold from a cloaked stack and is not chilled either. Spell
  Grounding still stops only the damage.
- **Embalmer's Pavilion fumes meet Magic Resistance.** Each living stack in
  the cloud loses the fumes less its own Magic Resistance; the targeting text
  shows the range when the stacks differ.
- **The battle AI reads Mirror Scales and Magic Resistance.** It no longer
  aims a single-target spell at a Faerie Dragon whose scales would turn it
  onto its own stack, and it weighs hostile effects by how much of them Magic
  Resistance lets through.
- **Casualty badges on the battlefield.** Hovering an attack shows how many
  of the target would perish beside the cursor and, below it, how many of
  the attackers the retaliation would cost. Aiming a damaging spell puts the
  same count above every stack it would hit, your own included. The numbers
  are the ones the status bar prints.
- **Attack forecasts count every blow.** The status bar and the badges add
  up both blows of a stack that strikes twice. The retaliation shown is the
  one the target makes after the first blow, and the second blow is struck
  by what is left of your stack.
- **First Strike in the forecast.** Against a stack with First Strike, the
  forecast has it hit your stack before your stack swings.
- **Storm Wings in the forecast.** A long voluntary flight now shows Shiva's
  Storm Wings in the attack forecast, as the blow itself already counted it.
- **Evasive Flight in the forecast.** The retaliation shown against Korbac's
  flying stacks is reduced by the hexes they flew, as the real one is.
- **Volley forecasts follow the shots.** Each shot of a volley is counted
  against the target as the earlier shots left it, and none after the target
  is destroyed. A stack that shoots back, through Counterfire or a ranged
  retaliation, shows its answer and the losses badge, and the shots after it
  are struck by what is left of your stack.
- **Pavise shows its real value.** The shot text names the 15% ranged
  Physical Resistance Pavise gives, not the old 25% reduction.
- **Eleven hero specialties whose names matched or echoed a perk, a spell or
  a creature ability have their own names:** Sylvia's Fresh Horses,
  Christian's Heavy Bolts, Vokial's Predator's Thirst, Alamar's Plague
  Warden, Jeddite's Chain of Souls, Adela's Anointed Ranks, Xsi's Iron Marrow,
  Ufretin's Grudgestone, Ash's Baptism of Fire, Alkin's Baleful Eye and Cyra's
  Arcane Aim. What they do is unchanged.
- **Attack forecasts include Luck.** The range of an attack or a volley, and
  of the answer to it, now reaches what a lucky strike, a Death Blow or a
  hero's double damage can add and what an unlucky strike can take away. When
  the top of a range needs such a roll, the line ends with "(with Luck)" or
  "(with double damage)". Perfect Fortune is certain, so it moves the whole
  range. The badges follow the same range.
- **Forecasts follow what the first blow ends.** Paralysis, Petrify and other
  effects that end when a stack is hurt, bonuses that end with a stack's own
  attack, Frozen with its Shatter, Armorer Bastion and Armorer Last Stand now
  change only the blows they really touch. Each blow after them is forecast
  as it lands, and Last Stand on your stack ends its attack, as it does.
- **Forecasts cover chances after a hit.** Attacks of creatures that cast a
  spell after they hit, such as Blind, Curse, Paralyze or a thunderbolt, and
  Freezing Touch now show a damage forecast. The range covers the blows with
  and without the effect, including a retaliation it cancels, and the line
  names the effect, as in "(with Blind)". Paralyzing Gaze takes the
  retaliation it would take in the fight.
- **Forecasts cover blows that depend on kills.** Ferocity's extra blows and
  Relentless Barrage's repeated volley, with the retaliations it provokes,
  are part of the forecast. They count only when the blows before them kill
  enough, as in the fight.
- **Forecasts cover what a hit sets off.** Death Stare, the Efreet Sultans'
  and the spell's Fire Shield, Life Drain and Vampirism are counted in the
  order the fight resolves them. Breath, clouds and chain lightning strike their
  further stacks before what ends with the blow, and Cleave's extra blow
  meets the pre-emptive strikes and reflection a blow of its own would. An
  attack with any other reaction to a hit shows the plain estimate instead.
- **Forecasts follow the way to the target.** Overwatch shots, Fire Wall,
  moats and Land Mines the attacker meets on its way, Quicksand that holds it,
  and a Skirmisher's shot after its move are counted. A move through other
  units or the gate, or a Secret Tunnel sortie, shows the plain estimate.
  Each blow is judged from where the attacker stands when it strikes, so
  Defiant through a Paralyzing Gaze now counts after a move. Guardian
  Spirit, Arcane Ward and Redemption shields take their part of each blow.
- **Forecasts keep what each blow leaves on the two stacks,** as the fight
  does: No Quarter, Vendetta, Soul Harvest, Toxic Spines, Serpent's Embrace,
  the Carts' shot effects and Focus Magic's charges carry into the blows after
  them. An Ogre's Bloodlust, a Consecrated Arms judgment or a ready Unshakable
  Faith ward shows the plain estimate instead. A stack Last Stand saves now
  meets the next blow Defending, as in the fight. Against Fire Shield and
  other damage sent back, the range also covers a first blow that falls one
  point short of a kill.
- **Forecasts carry the Tent's tonic, Arcane Reprisal, Charge and Redemption
  shields into the next blow;** an attack under Divine Fury or one that meets a
  stack rising again shows the plain estimate instead, and attacks whose path or
  spell before the first blow cannot be forecast say so in place of a number.
- **Forecasts against damage sent back** also cover a first blow whose Fire
  Shield, Bulwark or Arcane Reprisal kills one more of your stack, including
  on a protector; when a later blow or a strike before the first would change
  what comes back, the plain estimate shows instead.
- **Hovering an attack no longer stutters:** its forecast is kept while the
  same attack stays under the cursor and nothing in the battle changes.
- **Defiant is no longer used up when the retaliation is denied anyway,** as
  by a spell's retaliation block beside the attacker's own or by Feathered
  Feint's mark.
- **Forecasts account for the enemy hero's perks.** An attack forecast reads
  whatever changes what the attack deals or which blows it makes, such as the
  enemy hero's perks and specialties and an enemy creature's spells after a
  hit. Nothing else about the enemy hero is shown, and the older battle AI
  evaluates as before.
- **Computer heroes no longer wait behind the guards.** A computer hero that
  had used up every reward and unexplored path on its side of wandering
  monsters or an occupied neutral garrison rested every day for the rest of
  the game. It now attacks the guard or garrison it expects to beat with the
  smallest losses, when nothing else is worth a move. Neutral garrisons with
  troops now count as targets.

## 0.94.0-beta.24

Released 2026-12-16.

**Beta 23 saves load.** Beta 24 writes and reads save format 1209, like
Beta 23. Saves from Beta 22 and earlier still cannot be loaded. The code that
only served those older formats is removed.

- **Efreets join the Fire family.** Efreets and Efreet Sultans are immune to
  Fire damage only, like Fire Elementals, Firebirds and Phoenixes, and hold 15
  Magic Resistance. Burns and Fire Shield still pass them by, and other
  hostile Fire effects such as Curse and Blind reach them, weakened by their
  Magic Resistance.
- **No leftover spell immunities on the elementals.** The Fire, Air, Water and
  Earth families, Firebirds, Phoenixes and Efreets no longer refuse single
  spells such as Fireball or Meteor Shower. A spell of their
  immune element can be cast on them and deals nothing. Their element card
  has a title again.
- **No army is safe from Armageddon.** Armageddon deals Fire damage and
  Pierces Immunities: a stack immune to it (by spell level, Spell Grounding or
  Fire immunity) is treated as having the highest Magic Resistance instead, so
  Black, Gold and Red Dragons, Golems, the Fire family and Efreets take half.
  Every other stack meets its own Magic Resistance, creatures weak to Fire
  take more, and hero penetration applies as for any spell. Armageddon's Blade
  still protects its bearer's army. Fire specialties and Fire damage bonuses count
  it. The spellbook shows what it would do to each side before you cast it,
  and the AI counts its own losses before casting it. Spells can carry Pierces
  Immunities and their own Magic Penetration in their data.
- **Elemental Resistances.** A protection against an element is a Magic
  Resistance against that element's damage alone, up to the 50% cap. If more
  than one resistance applies to a hit, only the highest counts, so a Cabir
  with 15 Magic Resistance still takes half of Fire damage. An immunity still
  blocks it all and a weakness still adds damage. Cabirs and Cabir Masters
  again hold Fire Protection (50% Magic Resistance against Fire) and Water
  Weakness (25% more Water damage). Every immunity a spell can pierce says on
  its card that a pierced immunity still resists with 50% Magic Resistance. The creature window shows
  a new Elemental Resistances panel with Water, Fire, Air and Earth under the
  morale and luck boxes. The icons are provisional.
- **Leadership rows fit.** When the name and the value would touch, Leadership
  Efficiency drops its decimal and Leadership Cost shows the Requirement alone;
  the hover and help keep the full figures.
- **Enemy Leadership efficiency is read as it is.** Forecasts and the creature
  window now use an enemy stack's real Leadership efficiency instead of 100%,
  so the "Will retaliate" range of an over-limit enemy covers the damage it
  deals. The AI judges enemy stacks the same way.
- **Mirror Scales speak up.** When a hostile spell aimed at a stack would be
  turned by its Mirror Scales, the hover, the friendly-fire confirm and the
  Magic Arrow Overcharge window say so and forecast the damage on the stack it
  lands on. The battle log names the bearer and the receiver when it happens.
- **Why a spell deals nothing.** The hover and the battle log say when Spell
  Grounding or an element immunity stops a damage spell, for example
  "no damage: Spell Grounding 2".
- **Shrunk effects are logged as applied.** Curse, Sorrow, Doom and the other
  timed effects state the value and rounds left after Magic Resistance.
- **Melee Attack and Ranged Attack rows.** The creature window shows Melee
  Attack and, for a shooter, Ranged Attack on its own row, each as base
  (current) when a bonus changes it. Rows a creature does not use, such as
  Shots or Casts, are no longer left blank.
- **Hard Leadership.** The Maximum Stack row shows the stack's count of its
  maximum again, for example "5/8".
- **Shooters that fire twice.** The shot forecast now adds up every shot of
  the volley, so Marksmen show the damage and kills of both arrows.
- **Smaller fixes.** An invalid target for an area spell shows that it is
  invalid instead of an old status line, and the Heavenly Gale badge shows a
  whole percentage.
- **Heavenly Gale in the spellbook.** Its effect line shows the Ranged
  Resistance it grants again; in Beta 23 the row showed "!" because the text
  did not fit.
- **No chill on an immune stack.** Adelaide's Frost Mantle does not chill a
  stack immune to Water damage, such as Ice Elementals: an effect that comes
  with a damaging hit does not land where the hit does no damage.

## 0.94.0-beta.23

**Saves from earlier betas cannot be loaded; start a new game.** Beta 23
writes and reads only save format 1209.

Combat statistics are rebuilt around three Resistances. The creature window,
spell previews, battle forecasts and the battle log all show the values the
battle uses.

- **Melee Attack and Ranged Attack.** Every creature has both. A shooter uses
  Ranged Attack when it shoots and Melee Attack in melee, and no shooter loses
  half its damage in melee any more. Dedicated shooters such as Archers and
  Gogs strike at Melee 0; Orcs and Cyclopes keep a smaller gap; Beholders,
  Medusas, Enchanters, Royal Mummies and Titans fight equally well both ways.
  The creature window shows Attack as "melee / ranged".
- **Melee, Ranged and Magic Resistance.** Each reduces damage of its kind by a
  percentage. All sources of one Resistance add up and the total is capped at
  50%. Penetration then removes up to 25 points from the capped value. The
  creature window has a row for each of the three.
- **No spell is resisted outright.** Nothing rolls to reject a spell. Magic
  Resistance reduces spell damage and weakens hostile effects instead: a
  penalty such as Slow or Weakness keeps the share Magic Resistance lets
  through, and an effect such as Blind or Stone Gaze loses that share of its
  duration, never below 1 round. Spell previews state their figures before
  Magic Resistance.
- **Magic Shot.** Monks, Zealots, Magi, Arch Magi, Liches and Archliches shoot
  magic: the shot treats every target's Defense as 12 and only Magic
  Resistance reduces it. The Magog's fireball is an ordinary ranged shot again.
  The Power Lich is renamed Archlich.
- **Spell Grounding.** Iron Golems (1), Gold Golems and Wisps (2), Diamond
  Golems and Greater Wisps (3) take no damage from hero spells of that level or
  lower. The other effects of the spell still apply.
- **Creature Resistances.** Stone Golem 40 and every other Golem 50 Magic
  Resistance; Wisps 50; Dwarf 25, Battle Dwarf 35, Crystal Dragon 25; Fire and
  Energy Elementals, Firebirds and Phoenixes 15. Living Armor has 50 Melee and
  Ranged Resistance and twice its former Health; a Phantom has twice its former
  Integrity. Fire creatures are no longer immune to the whole Fire school:
  Fireball, Inferno and Armageddon still cannot target them, and other hostile
  Fire effects reach them, weakened by their Magic Resistance.
- **Protective spells.** Holy Armor grants Magic Resistance up to 40, Heavenly
  Gale Ranged Resistance up to 35, Shield of Chaos all three Resistances up to
  50, each rising with Spell Power. Misfortune lasts long enough that a target
  with Magic Resistance still loses its Luck for more than a round. Ice Bolt
  no longer slows movement.
- **Equipment and skills.** Garniture of Interference gives the hero's army 5
  Magic Resistance, Surcoat of Counterpoise 10 and Boots of Polarity 15.
  Armorer, Steadfast Soul, Perfect Mount, Avlee's Gift, Treantmoot and the
  Unicorn aura give Resistance in the same way. The Badge of Courage gives
  +1 Morale and nothing else.
- **Former chances, now certain.** A Faerie Dragon's Mirror Scales turn the
  first hostile single-target hero spell cast on it in each battle onto its
  nearest enemy stack. Ufretin's Dwarves return the spell damage their Magic
  Resistance keeps out to their nearest enemy stack. Unshakable Faith wards
  off the first hostile creature affliction after each Steadfast Soul prayer.
- **Battle AI.** The computer values Resistance equipment on the adventure
  map, projects every spell through Magic Resistance and Spell Grounding, and
  does not waste a single-target spell on a Faerie Dragon whose Mirror Scales
  are still unused.
- **Recruitment growth.** The New Horizons options offer weekly creature
  growth of 50, 75 or 100 percent; a map's own rule applies when no choice is
  made.
- The Rampart Might class is named Warden.
- **Ability cards.** Magic Shot and Spell Grounding have their own icons, an
  arcane arrow wreathed in lightning and a bolt through a standing stone.
  Resistance abilities such as Tempered Shell and Flame Body, Magical Damage
  Immunity and Runic Endurance show fitting existing icons instead of an empty
  box. The Mirror Scales text fits its card.
- A fresh Steadfast Soul prayer restores only a spent Unshakable Faith ward.
  It no longer gives Faerie Dragons a second Mirror Scales turn in the same
  battle or gives a disrupted shooter its Ammo Cart supply back.

## 0.94.0-beta.22

**Saves from Beta 18 and earlier load again.** Betas 19 to 21 refused them
with "Stale or forged resolved Leadership metadata".
Beta 22 writes save format 1205 and loads saves from format 1164 on.
Earlier betas cannot open a save written by Beta 22.
Supported older saves retain their captured rules, including the earlier
Cart, Tent and Fleetfoot rules.

- **The Elemental Tides orb now swirls and materialises.** The white spiral
  drawn over the orb is gone: the orb's own flame, cloud, water or earth
  circulates inside the glass. The orb fades and grows into place with a glow
  of its element's colour instead of popping in, and at a Tide change the old
  orb shrinks away before the next one appears.
- **Heroes always start with their full army.** Every creature stack and war
  machine listed for a hero is now certain; the second and third used to
  appear 88% and 25% of the time. Hard Leadership still limits each stack to
  what the hero can command. This applies to new games and to heroes that
  arrive in the tavern from now on, including in older saves. The starting-hero
  preview no longer prints a chance under each unit unless a map or mod lowers
  one.
- **Authority stays out of sight when Leadership is Off.** The class skill
  odds no longer list it or count its weight, the hero development window has
  no Leadership page, the in-game wiki leaves the Skill out, and the battle
  option "Show Leadership Efficiency" is disabled. A campaign bonus that would
  grant Authority grants Discipline at the same rank, like every other grant,
  and never lowers a Discipline rank the hero already has. Authority's
  description now reads the same under Soft and Hard Leadership: it only
  raises effective Leadership and gives no damage bonus of its own. The hero
  window's Leadership help describes stack maximums under Hard Leadership
  instead of Soft's falling contribution.
- **Capturing an enemy hero's artifacts no longer freezes the game.** When the
  winning hero also gained a level, the game stopped responding after the
  level-up choice until another window was opened and closed. The captured
  artifacts are now shown first, then the level-up, as after any other battle.
  If a captured artifact completes a combination, the question whether to
  assemble it now comes after the level-up; answered earlier, the server
  refused the assembly.
- **Ammo Carts and First Aid Tents are sturdier but melee hits them harder.**
  They start with 4 hit markers plus 2 per 20 Supply. Reinforced Pavilion and
  Well-Stocked each add 2, and Salvage Crew adds 4. Each landed melee strike
  removes 2 markers. A ranged strike or a direct damaging spell removes 1,
  Counter-Battery removes 2, and periodic damage removes none. Ballistae and
  Catapults keep ordinary hit points.
- **Fleetfoot** now gives friendly creatures +1 Speed after each Wait. The
  bonus lasts through the end of the activation the creature resumes in that
  round and is renewed by every Wait. It no longer applies to the first
  activation of combat.
- Enemies marked by **Hunting Pack** show a PACK badge and a status row with
  the remaining duration. Patient Hunter's text now states that only the
  first shot of a multi-shot attack gains its bonus.
- The Wait button explains why a stack cannot become Concealed: already
  Concealed, harmed this round, Concealed last round, Sanctified, or no
  hiding places left.
- The battle log reports when the Enchanted Quiver's Force Arrow stuns a
  target and when a stunned stack loses its activation. The Quiver's
  description now says the stun costs the target's next Creature Activation,
  including one granted by Morale or Second Wind.
- The NH Options tab has a **Use as default** checkbox. While it is checked,
  new games open with your current NH Options instead of the built-in ones.
  Unchecking it restores the built-in options. Saved games and campaigns are
  unaffected.
- **The New Horizons AI now plays every computer side.** Quick Combat,
  auto-fight, enemy and allied heroes and neutral armies all use it, on the
  adventure map and in battle. The "Battle AI" choice is gone from Battle
  Options, and the launcher no longer offers AI choices. Older saved choices
  are ignored.
- **Computer players build their economy and field more heroes.** A computer
  player now builds its Town Hall and City Hall, and what they require,
  before it spends gold on troops, and keeps the price of the next step back
  while it saves. It hires a second hero at once and may field two more
  heroes than it has towns. A large computer army now accepts a costly fight
  against an enemy hero or town when it expects to win, and it rates a
  high-level enemy hero as more dangerous than a novice.
- **Computer players recover from refused requests.** A computer player no
  longer repeats an answer, a move or an end of turn that the game refused,
  which could freeze its turn. In battle it falls back to Defend when an
  action is refused, and a refused deployment move still ends the tactics
  phase. It also no longer tries to move a governor into a garrison whose
  troops cannot join the hero's army.

## 0.94.0-beta.21

Beta 21 keeps save format 1204 and the minimum supported format of 1164.
Supported older saves retain their captured rules.

- Fresh profiles now use **HorizonsAI** on the adventure map and
  **HorizonsBattleAI** in combat. They handle recruitment, town development,
  Governor projects, hero progression, Orders, spells and faction support
  machines. Existing controller selections remain available.
- Computer players finish post-battle level-up choices before moving again.
  This prevents the server warning about unanswered queries during their turn.
  Adventure planning also accounts for a town's visiting hero and garrison
  together and follows known subterranean connections.
- Terek gains **Mens Sana in Corpore Sano**, granting +1 Spell Power per
  3 Attack and +1 Knowledge per 3 Defense under his new specialty rules.
  His specialty icon and biography now match it, while his original portraits
  are preserved. Caravan preparation and Governor research account for these
  derived attributes correctly.
- Governor office feedback and caravan movement previews are corrected.
  Rehiring a hero on the same day preserves movement already spent.
  Town-name specializations retain their effects after translation or renaming,
  and Grail creature growth agrees with its preview under handicaps.
- Combat repairs distinguish temporary protection from lost creature health
  when predicting casualties and resolving Pain Altar payments. Additional
  fixes cover faction Cart effects, two-hex targeting and morale interactions.
  Plague uses its intended hit animation.
- Saving writes and flushes a replacement before replacing an existing slot,
  reports failed writes correctly and protects the current autosave during
  pruning. Campaign transitions retain permanent primary-skill rewards, and
  town-building bonus identifiers survive siege serialization.

## 0.94.0-beta.20

Beta 20 writes save format 1204 (minimum supported save format remains 1164);
supported older saves retain their captured rules.

- **Town-name specializations (Heroes V model):** Every town name across all nine
  factions (144 names, 55 specializations) now grants a thematic intrinsic
  specialization with Antagarich lore, creature/building/economy hooks, AI
  valuation, and updated Town Hall & income tooltips. Hovering a town's name
  shows its specialization; clicking opens the specialization panel with clear
  portrait spacing and gold-parchment lore.
- **Town Special Buildings quick-access button & modal:** Added a dedicated town
  screen button beside the Caravan button to open or choose among built
  interactive and visiting unique buildings (including Gates of Hell, Artifact
  Merchants, House of Wisdom, Elemental Nexus, Portal of Summoning, and weekly
  visiting structures) with clean framed rows and right-click details.
- **Caravan button art:** Refined the town Caravan icon with a slimmer trotting
  horse silhouette and wider-spaced spoked wagon wheels.
- **Battlefield Ammo Carts, First Aid Tents & combat clarity:**
  - Ammo Carts no longer grant unlimited ammunition; their battlefield role is
    their faction effect while standing.
  - Multi-strike attacks against war machines (such as Wolf Riders' double
    strike) now remove one hit marker per landed strike.
  - Right-clicking a deployed faction Cart or First Aid Tent portrait in battle
    now shows its faction machine name and effect instead of the generic stock
    machine card.
  - Added combat UI readouts for **Bloodrage** damage increases on creature
    windows and **Soul Reliquary** Spell Power gains in battle.
  - **Embalmer's Pavilion** now plays a toxic-fume animation when acting, and
    **Umbral Obelisk** Medusa shots play a gaze ray instead of Magic Mirror.
  - **Elemental Tide** orbs now stay fixed in place with an internal swirling
    animation.
- **Conflux town-selection UI:** Corrected Wisp placement in the New Game town
  alignment popup.

## 0.94.0-beta.19

Beta 19 also includes the Beta 18 Windows launcher fix below, as Beta 18 was not
published separately. Beta 19 writes save format 1203 (minimum supported save
format remains 1164); supported older saves retain their captured rules.

- The Conflux hero Gelare is now **Elandris**, with a new biography and a new
  specialty, **Connoisseur of Ancient Tomes**, shown as a sealed scroll bundle:
  he buys spell scrolls at the House of Wisdom at a 30% discount, plus 2
  percentage points per hero level, up to 90%.
  It does not stack with Hoarder: the cheaper price applies. Saved games keep
  Wise Benefactor for heroes that already had it.
- Every **House of Wisdom** replaces its six scrolls with six new ones on the first
  day of each month. Each town has its own selection; a bought scroll stays gone
  until the next month. Saved games refresh at their next month start.
- New Game has a new **NH Options** tab beside Advanced Options for the New
  Horizons match rules. The neutral army size setting moved there from Extra
  Options. Saved games and the in-game scenario information show the rules
  read-only.
- The **Leadership** slider on NH Options chooses **Off**, **Soft** (the default
  and the current rules) or **Hard** for each new match. The choice applies to
  every player and the AI and stays fixed for the whole match. Existing saves
  load as Soft; saves with `nhnoleadership` on keep that override.
- With Leadership **Off**, every stack attacks at full strength regardless of
  its size, and Leadership never limits troop counts. Authority is no longer
  offered at level-up, taught or given as a random reward; a map or event that
  grants Authority gives Discipline at the same rank instead. Lord of the Dead
  gives Skeletons and Skeleton Warriors +25% maximum Health in combat, the
  Necromancy description drops its Leadership discount, and Develop Dwelling
  works at a fixed rate. The hero window omits its Leadership cell and the
  creature window omits its Leadership rows.
- With Leadership **Hard**, each hero can command at most Leadership ÷
  Leadership Requirement creatures in a stack, and every creature fights at
  full strength. Recruitment, upgrades, transfers, joining neutrals, banks,
  rewards and Necromancy accept only what fits. The recruitment window shows
  how many creatures the stack can still take, and rejections name the limit.
  A stack above its limit, for example from a map or a lost bonus, keeps every
  creature and is marked **Over limit**. It takes no more troops until it is
  back within the limit, but it can still be split or moved.
- The **Town Development** checkbox on NH Options turns the governor system on
  (the default and the current rules) or off for each new match. Without Town
  Development, towns have no governors, stewards, Town Levels, town
  specializations, jurisdictions or governor projects; Halls earn and cost the
  classic Heroes III amounts; and skill and perk descriptions drop their
  Governor effects. Existing saves keep their rules.
- **Stewardship** now raises the Gold of every Hall in your kingdom by 20%
  while any of your heroes has it (holders do not stack). A governor with
  Stewardship still contributes 1,000 Gold a day instead of 500. Existing saves
  keep the old remote-steward perk.
- Clavius's specialty is now **Grave Profiteer**: after each battle he earns
  Gold equal to 25% (+1 point per level, up to 50%) of the normal recruit cost
  of the creatures his Necromancy raised into his army. Existing saves keep
  Lord of the Crypts.
- The **March** checkbox on NH Options keeps **Day's March** on (the default)
  or turns it off for the new match. Off removes the limit that tired troops
  put on the hero who receives them, together with its warnings and markers,
  so heroes pass armies along as in Heroes III. Saved games keep their setting.
- The **Caravans** checkbox on NH Options keeps Caravans on (the default) or
  turns them off for the new match, for every player and the AI. Off removes
  the town Caravans button (the classic Split button returns) and every
  caravan order; heroes carry armies and dwellings recruit as in Heroes III.
  Saved games keep their setting.
- The Stronghold's Escape Tunnel is now the **Secret Tunnel**. During a siege
  of the town, defending melee creatures that do not fly can make sorties:
  they pass beneath the walls, gate and moat to attack an enemy outside the
  walls within their movement range, take its retaliation and return to their
  starting hex. The tunnel no longer allows a retreat from the siege. Towns in
  older saves get the new effect when loaded.
- **Conflux** gains the **Faerie**, a second upgrade of the Sprite. Its
  Faerie Dust gives each attack a 20% chance to Blind the target for one
  round. The **Faerie Garden** (2000 Gold and 5 Mercury, after the Sprite
  dwelling and Mage Guild level 2) recruits Pixies, Sprites and Faeries, and
  Sprites upgrade to Faeries in town or at the Hill Fort.
- The **Elemental Nexus** replaces the Garden of Life in new matches (3000
  Gold, 5 Mercury and 5 Crystal, after Mage Guild level 2). Its orb starts as
  **Rainbow**, adding 1 to the weekly growth of every Elemental line; clicking
  it lets you focus **Air**, **Water**, **Fire** or **Earth** instead for +4 to
  that line. The mode can change once per week and applies from the next
  week's growth. Saved games keep any Garden of Life already built.
- The Faerie's ability card is now titled **Faerie Dust**. Creature ability
  cards for spells cast on attack, such as the Unicorn's Blind, the Black
  Knight's Curse and the Dragon Fly's Dispel, show the spell's original small
  icon inside the card instead of the larger spellbook picture that spilled
  over the card text.
- The nine faction Ammo Carts beside the hero in battle use their repainted
  artwork. Their hit and destruction animations are also packed, ready for
  the carts to become battlefield machines.
- The portraits of Vulnavia, Seth, Veyra, Lacus, Orun and Kalt have softer
  fine detail so they sit better beside the original heroes.
- The Cavalier's and Champion's **Jousting Bonus** card, and the same ability
  granted by The Chosen, is now called **Charge**; the Pikeman's card reads
  **Charge Immunity**. The Wisp's card now reads **95% Magical Damage
  Reduction**.
- The Dungeon's support cart, the Obelisk of Malassa, is renamed the **Umbral
  Obelisk**, and the Fortress tent, the Witch Doctors' Hut, is renamed the
  **Witch's Hut**. Their effects are unchanged, and heroes in saved games keep
  them.
- Ammo Cart **Stores** are gone. A Cart no longer uses up Stores in battle, the
  Blacksmith no longer sells refills, and the equipment icon no longer shows a
  Stores count. The Governor **Foundry** project is no longer offered; Foundry
  ranks in saved games stay but have no effect, and nothing is refunded.
- Veyra, Lacus, Orun, Fiur, Kalt and Seth have calmer colour and lighting in
  their portraits, Vulnavia's small portrait is a framed close-up like the
  original heroes, Gem and Elandris have new portraits, and Solmyr's specialty
  icon is a storm cloud with a forked bolt.
- Luna's portrait gets her Heroes II look, and Inteus, Aenain and Grindan are
  repainted.
- The creature window's **Magical Protection** row no longer shows 0% for
  Wisps, Golems and other stacks whose all-school protection works only
  against spells and magical abilities. It shows that value with a `*`, for
  example **95%\*** for Wisps, and its help lists the spell value and the
  value against normal magical creature attacks, such as a Lich's cloud.
  Combat damage is unchanged.
- The Conflux Planeswalker class is renamed Avatar.
- The **Ammo Cart** now stands on the battlefield beside the First Aid Tent, in
  its faction's artwork. Both have **hit markers** instead of Health: 2, plus 1
  for every 20 Supply. Each attack, spell or area effect that hits one removes
  one marker, however much damage it deals; poison, burning and other effects
  that tick remove none, and a Ballista's second shot at the same machine
  removes none. Counter-Battery removes 2. The markers show below the machine.
- A destroyed Cart stops supplying ammunition and its faction effect ends at
  once. A destroyed Cart or Tent is lost after the battle, whether the hero
  wins or not, unless the hero has Recovery Teams. The Catapult is unchanged.
- **Quartermaster** perks are revised. Basic: Quartermaster's Contacts (the
  Blacksmith sells Carts and Tents for 25% less), Swift Orderlies, Reinforced
  Pavilion (Tent +1 hit marker) and Well-Stocked (Cart +1 hit marker).
  Advanced: Medical Supplies (the Tent acts with 20 more Supply), Ordnance
  Supplies (the Cart's effect uses 20 more Supply), Salvage Crew (when the Cart
  or Tent is destroyed, the other gains 2 hit markers) and Spare Parts (the
  first hit on each machine removes no marker). Expert: Master Quartermaster
  (+20 Supply) and Recovery Teams (a destroyed Cart and Tent return after any
  battle the hero survives). Surgeon, Battlefield Medic, Field Workshop, Ready
  Reserves, Forager, Triage and Supply Line are retired.
- Saved heroes keep their picks in the same places: Surgeon becomes
  Quartermaster's Contacts, Battlefield Medic Medical Supplies, Field Workshop
  Salvage Crew, Ready Reserves Spare Parts, Forager Ordnance Supplies, Triage
  Recovery Teams and Supply Line Master Quartermaster.
- Vulnavia and Gem now start with Swift Orderlies, and Rion and Verdish with
  Reinforced Pavilion, each with Basic Quartermaster.
- The **Charge** ability card of Cavaliers and Champions has its own icon, a
  lance smashing through a shield, instead of the Charge! Order icon.
- Five faction Carts have new effects while they stand (S is the hero's
  Supply). Royal Supply Wagon: friendly creatures gain 1 + S/60 Speed and the
  same Initiative, counted once. Muster Drum: friendly creatures gain the round
  number plus S% of it as Attack each round. Elemental Prism: friendly
  Elementals take 25% + 0.5 points per Supply (up to 80%) less of their spell
  vulnerability and opposing-family bonus damage. Soul Reliquary: each enemy
  creature killed adds a soul worth 1 + S/60 Spell Power, up to half of the
  hero's starting Spell Power plus S/120 of it; the bonus is lost with the
  Reliquary. Arcane Capacitor: each landed Mage or Arch Mage shot removes
  5 + 0.1 points per Supply of the target's Magical Damage Reduction until the
  battle ends. The Enchanted Quiver's Luck, the old Wagon output bonus, the
  Capacitor's Mana refund, the Reliquary's restoration, the Drum's round-one
  Initiative and the Prism's damage reduction are removed.
- **Regeneration** and **Mass Regeneration** now bring back fallen creatures.
  While the spell lasts, the stack marks its share of all the health it loses,
  including the health of creatures that die. At its next activation the
  marked health heals wounds first and then permanently restores fallen
  creatures, up to the stack's size at the start of combat. Summoned stacks
  still only heal wounds, and a stack that is wiped out keeps nothing. The
  spell's status tooltip shows how many creatures the next activation revives,
  and the combat log reports them.
- Four faction **First Aid Tents** have new actions. Castle's **Hospitaller
  Pavilion** treats a living stack for 60 HP plus 2 per Supply and no longer
  cleanses. Academy's **Arcane Ward Tent** removes an ally's oldest harmful
  spell and returns 1 Mana plus 1 per 20 Supply to its hero. Fortress's
  **Witch's Hut** treats for 30 HP plus 1 per Supply and casts a random
  Regeneration, Hydra's Vitality or Vampirism the ally lacks, with Spell Power
  equal to Supply. Stronghold's **Shaman's Yurt** gives a tonic: the ally's
  first melee attack on its next turn restores 35% plus 0.25 points per Supply
  of the damage it deals, up to 65 HP plus 2.25 per Supply. Restored HP heals
  wounds first, then fallen creatures. A faction Cart's or Tent's creature
  window in battle shows the machine's own name, and a Tent's window also shows
  its action's current value. Extra effects held from older saves are dropped.
- The remaining four faction Carts have new on-hit effects while they stand (S
  is the hero's Supply). **Enchanted Quiver** (Rampart): Wood Elves and Grand
  Elves ignore 50% of Creature Defense and roll once after the full volley
  (10% + 0.25 percentage points per Supply) to push the surviving target up to
  3 hexes away and stun it through its next normal turn. **Hellforge**
  (Inferno): Gog and Magog shots ignite the primary target's hex; ending its
  next activation there deals Fire damage equal to 15% + 0.15 points per Supply
  of the HP removed by the shot. **Umbral Obelisk** (Dungeon): Medusae and
  Medusa Queens fire a ranged gaze using no ammunition that ignores distance
  penalty and can petrify at range (20% + 0.20 points per Supply). **Venom
  Cauldron** (Fortress): Lizardman and Lizard Warrior shots Poison susceptible
  targets for two activations (5% + 0.05 points per Supply of HP removed per
  tick).
- The remaining five faction **First Aid Tents** have new multi-target actions.
  **Grove Sanctuary** (Rampart) distributes a shared pool of 75 + 2.5 HP per
  Supply across friendly stacks within one hex (up to 25 + 0.9 HP per Supply
  each, redistributing unused shares). **Embalmer's Pavilion** (Necropolis)
  releases toxic fumes in a one-hex radius affecting both sides, restoring
  Undead and dealing fixed damage to living stacks (20 + 0.75 HP per Supply).
  **Pain Altar** (Inferno) sacrifices HP from one friendly living stack (2 HP
  per 3 HP restored, leaving at least 1 HP) to restore another friendly stack
  for up to 80 + 2.5 HP per Supply. **Shadow Apothecary** (Dungeon) treats one
  ally for 25 + 0.9 HP per Supply and may relocate it up to 1 + floor(S/30)
  hexes to a free legal hex (not across siege walls). **Elemental Sanctuary**
  (Conflux) treats one chosen friendly Elemental stack for 40 + 1.5 HP per
  Supply and divides a further 30 + 1.25 HP per Supply across other injured
  friendly Elementals outside the opposing family.
- All nine faction Ammo Carts have dedicated turn-queue icons and battle
  portraits, and six revised Quartermaster perks (Quartermaster's Contacts,
  Medical Supplies, Salvage Crew, Spare Parts, Ordnance Supplies and Recovery
  Teams) have dedicated perk icons.
- **Governor projects** expand with seven new general projects (Tax Reform,
  Public Works, Commodity Exchange, Forestry, Armory Drills, Scriptorium and
  Ossuary Rites), a creature-growth **Fishery**, and eleven **faction programs**
  (retiring the older caravan-era projects). Six unique town buildings are
  revised, including Brotherhood of the Sword (+100 Leadership training for
  visiting heroes) and click-to-activate Gates of Hell.
- The **Town Governor** window is simplified with a compact amber experience
  bar, full resource costs shown directly on every project row, a Town Level
  ETA readout, and a confirmation dialog before commissioning projects.
  Adventure Options are tidied up and the Elemental Tide orb uses a subtle
  hover glow.
- Conflux's faction Skill is now **Elemental Tides**. Each combat round brings
  one tide in the order Fire, Air, Water, Earth, starting with Fire in round 1.
  Elementals of that element gain its bonuses for the round: Fire +25/35/50%
  damage; Air +25/35/50% Initiative, +3/5/7 Attack and +1/2/3 Speed; Water
  +3/5/7 Defense, and their attacks slow the target's Speed and Initiative by
  15/20/25% until it next acts; Earth 15/25/35% less physical damage and one
  more retaliation. No spell or Mana is needed. A tide orb in the battlefield
  sky shows the current tide; hover it for the next tide and right-click it
  for the effects. Stacks in the tide show its emblem in the turn queue.
- Ten new Elemental Tides perks replace the Attunement perks: Ember Wake, Gale
  Strike, Riptide and Bedrock (Basic); Spirit Current, Confluence, Ebb and
  Swell (Advanced); Phoenix Tide and Lingering Tide (Expert). Conflux heroes
  start with one of the new Basic perks. Saved games keep Elemental Attunement
  and its perks.
- **Air Elementals** are now shooters with 12 shots. Aenain's **Storm Herald**
  keeps its chained shots and no longer grants shooting.

## 0.94.0-beta.18

- Fixed a Windows launcher error (`$script:NHLogPath` undefined under strict
  mode) that prevented **Install update** from installing newer beta releases.

## 0.94.0-beta.17

- The hero window displays the green Leadership gain for the next level beside
  the current rating.
- Type `nhnoleadership` in adventure chat to toggle Leadership efficiency for
  the whole match. While bypassed, stacks on both sides fight at full efficiency.
  Type the command again to restore the normal rules.

## 0.94.0-beta.16

- Towns display their development level. Higher-tier buildings can require town
  development alongside their building prerequisites.
- Town specializations provide local benefits. Click the town name to inspect
  the specialization or rename an owned town. Hold right-click for a compact
  preview. Hover the Town Level to see how buildings and governor XP apply.
- Governor experience at each eligible dawn reflects town development and
  applicable specialization and skill bonuses.
- Foundries provide a shared weekly Ammo Cart Stores allowance. New Cisterns
  refill portable Buffer Mana.
- Beta 16 writes save format 1187. Supported older saves retain their captured
  rules, including the original Cistern recovery in Beta 15 saves.

## 0.94.0-beta.15

- Governor commissions are grouped into Terrain, Economic, Military, Magic,
  Logistics and Faction. The picker uses new project art and shows each offer's
  effect, target and next rank where applicable. Right-click for the full cost,
  effect and work estimate. The Mage Guild workbench leads directly to Magic
  offers through the Spell Research window.
- The Steward Reminder again warns about a vacant governorship when a hero is
  eligible, and says when that hero needs to enter town.
- In a fresh match, each player's first paid Tavern hire costs 1,000 Gold.
  Later hires cost 2,500 Gold. Starting heroes and free recruits leave the
  discount available. Supported older saves keep the ordinary Tavern price.
  Beta 15 writes save format 1185.

## 0.94.0-beta.14

Governors administer towns and the surrounding region. Assign a hero from the
town portrait. The crown shows whether the town has a governor.

- Governors earn administrative experience, advance projects and grant their
  benefits at dawn while inside the assigned jurisdiction. Fortifications and
  the Expand Jurisdiction project increase its reach. Show the boundary from
  Adventure Options or with Shift+J. The preference starts off, and the
  Steward Reminder starts on.
- Commission projects to develop mines and dwellings, post Rogue guards, and
  improve town buildings. Developed dwellings can share their recruitment stock
  with the town. Regional and faction projects develop through rank V.
- The Mage Guild workbench opens Spell Research. Completed research adds
  spells to the town's teaching list alongside its original spells.
- Hall construction and income use the new lower Gold values in fresh games.
  Pastures, Fisheries and other regional projects can supplement town income.
  Necropolis can salt eligible land for Skeleton growth. Land orders select
  eligible tiles automatically and preserve the adventure map's terrain art.
- The adventure map shows reserve and daily income for each resource. Town and
  Kingdom Overview bars display stock amounts. Right-click the town's income
  to see its sources, including its Hall, governor and active projects.
- Rion, Gem and Vulnavia receive their faction's Tent in fresh default starts.
  Authored starting equipment and equipment already in play are preserved.
- Start a new game for the new regional rules. Supported older saves retain
  their captured rules. Beta 14 writes save format 1184.

## 0.94.0-beta.13

Caravans move recruited creatures and town garrisons between friendly towns.
This release also includes the approved hero portraits and faction Tent artwork.

- A town's Caravan button opens Dwellings, Towns and In Transit. Buy creatures
  from owned external dwellings or send creatures from an owned town's physical
  garrison to a town belonging to you or an ally. Transport has no extra fee.
- Caravans begin moving on their owner's next turn. They follow explored land
  routes and paired Subterranean Gates, using a daily movement allowance of
  1,500 points. If a route is blocked or the destination cannot fit the whole
  cargo, the shipment waits intact and retries on a later turn.
- Redirect travelling cargo to another friendly town, or recall a town shipment
  while its origin remains friendly. A captured destination suspends delivery
  until you choose a friendly destination. Cargo retains its experience,
  equipment and portable training through travel and save/load.
- The computer can order caravans through its ordinary recruitment and town
  defense planning. It accounts for incoming shipments, reserved resources and
  arrival times, and leaves at least half of each donor stack at its origin.
- Start a new game to enable Caravans. Earlier supported saves keep Caravans
  disabled and the original Split Army button. Saves use format 1181, retaining
  captured caravan settings, journey progress and cargo. Supported formats
  1164 through 1174 and 1176 through 1181 remain readable.

- Castle's Hospitaller Pavilion now clears two harmful spell effects at Supply
  60 instead of 75, so a hero with Expert Quartermaster reaches it. Faction
  Tent and Cart descriptions now say that their strength comes from Supply.

- The Blacksmith shows each faction Ammo Cart and First Aid Tent with its own
  icon, and the Gold coin no longer covers the first digit of the price.

- New hero portraits in the Heroes III style for Veyra (now a glowing wisp),
  Lacus, Orun, Kalt, Seth and Vulnavia, and a touched-up Fiur.

- Each faction's First Aid Tent now wears its faction's colours in battle, with
  the original Tent's banner flown plain in the faction colour. Its portrait
  stands in front of the faction's own creature background (Academy's is the
  desert), and its queue and inventory icons match. Conflux's Tent has its six
  coloured panels and Necropolis's is the black embalming Tent.

## 0.94.0-beta.12

Healing restores fallen creatures, every faction gets its own Ammo Cart and
First Aid Tent, and the new Quartermaster Skill commands them.

- Healing now brings fallen creatures back. Cure, Life Drain and the First Aid
  Tent heal a stack's wounds first and spend the rest on its fallen creatures,
  who stay in the army after the battle. Summoned, cloned and phantom creatures
  never become permanent. The preview and the combat log show the HP healed and
  the creatures restored.
- Cure removes one random physical affliction, such as Poison or Disease,
  before it heals, instead of letting you pick one. It can target a stack that
  only needs the affliction removed. Life Drain heals from the HP the enemy
  actually lost.
- Each town's Blacksmith sells its faction's own Ammo Cart and First Aid Tent
  beside the Ballista, for example Castle's Royal Supply Wagon and Hospitaller
  Pavilion or Necropolis's Soul Reliquary and Embalmer's Pavilion. A traded item
  keeps its faction and uses the values of the hero who carries it; its tooltip
  in the hero window and in the town shows them.
- The Ammo Cart is no longer a battlefield unit. It stands beside the army,
  cannot be attacked and gives your shooters unlimited ammunition. Each faction's
  Cart adds a passive benefit: stronger Ballista, Catapult and Tent output
  (Castle), Luck for the first shot each round (Rampart), a Mana refund on the
  first paid spell each round (Academy), Fire damage on the first hit of each
  attack (Inferno), Undead restored when an enemy stack falls (Necropolis),
  Defense-piercing shots (Dungeon), Initiative in the first round (Stronghold),
  poisoning shots (Fortress) or Magical Damage Reduction (Conflux).
- Each faction's First Aid Tent has 250 HP and Initiative 5, treats one ally
  each round and adds its own effect: Castle's removes harmful spells, Rampart's
  heals again on the patient's next turn, Academy's absorbs spell damage,
  Inferno's burns the next melee attacker, Necropolis's restores Undead better
  and treats living creatures at half strength, Dungeon's and Stronghold's
  strengthen the patient's next attack, Fortress's cures Poison and reduces
  physical damage, and Conflux's grants Magic Resistance. A Tent can treat a
  healthy stack when its effect helps.
- Battlefield Medic adds 50% to the part of a Tent treatment left for fallen
  creatures after wounds are healed. The new Expert perk Triage makes the Tent
  also treat the most injured other stack at half strength; new heroes are no
  longer offered Fortification Engineer.
- New hero: Vulnavia replaces Septienna in the Necropolis roster of new games;
  maps and campaigns that name Septienna keep her. Vulnavia's Embalmer specialty
  strengthens an Embalmer's Pavilion's treatment by 10% at level 1 and 2% per
  further level, up to 50%. She starts with Plague.
- Every Ammo Cart variant costs 3,000 Gold; Academy, Inferno and Stronghold
  Blacksmiths sell their Cart for 2,250. A Cart holds 3 Stores and each battle
  its hero fights uses one. Without Stores the faction benefit stops, while
  shooters keep unlimited ammunition. Buy Stores back at any friendly town's
  Blacksmith for 300 Gold each. The equipment icon, its tooltip and a right-click
  on the Cart in battle show the Stores and whether the benefit is active. Carts
  in older saves load full.
- New Skill: **Quartermaster** (Martial, all heroes). It governs the First Aid
  Tent and the Ammo Cart and raises the new **Supply** rating: +20, +40 and +60
  at Basic, Advanced and Expert. Basic Quartermaster gives direct control of the
  Tent; without it the Tent picks its own patients. Every Tent and Cart formula
  now reads Supply instead of Siege, including the Royal Supply Wagon's rate.
  Siege still drives the Ballista, Catapult and town towers.
- Quartermaster perks: Surgeon, Swift Orderlies (Tent Initiative 8),
  Reinforced Pavilion (Tent HP +50%), Well-Stocked (the Cart holds 4 Stores),
  Battlefield Medic, Field Workshop, Ready Reserves (the former War Machines
  perk "Quartermaster", now Advanced, which needs a Cart with a Store), Forager
  (Stores cost 150 Gold, and a won battle that empties the Cart leaves it 1
  Store), Triage and Supply Line (Cart benefits limited to the first use each
  round apply to the first two; standing Cart benefits +25%).
- War Machines gains Ballista perks that work with your spells: Spell-Marked
  Quarry, Spell Conduit, Mana Bolts, Runic Bolts and Arcane Volley. Class offer
  weights for both Skills now follow the Heroes III class tables.
- Vulnavia, Rion, Gem and Verdish start with Basic Quartermaster and Surgeon
  instead of Basic War Machines and Surgeon.
- The hero window shows Supply beside Siege, with its own icon and help.
- Saves started on an earlier Beta 12 build with faction equipment adopt
  Quartermaster on load: Surgeon, Battlefield Medic, Field Workshop, Triage and
  Ready Reserves move to Quartermaster at the rank they need, and War Machines
  keeps its rank. A moved perk without a Quartermaster perk below it, or a second
  one at the same rank, is returned as a fresh choice. Older saves keep their
  rules.
- Quick combat and computer battles are faster, and the battle AI's choices do
  not change: about 23% faster against Galthran, 21% against Charna and 5–8%
  in Conflux battles. Aura specialties no longer make the AI recheck every
  stack's absent status effects, and it finds stacks and Consecrated Arms
  prayers without scanning the whole battle each time.
- Nagash starts with Basic Sorcery instead of Estates. Saves and maps that
  captured his old start keep it.
- Nagash's Hoarded Power has its own specialty icon. A new game no longer grants
  a Buffer on the opening day, so a fresh Nagash shows 25/25 mana on day 1 and
  the Buffer grows from day 2 up to its cap. The hero window explains the nightly
  recovery and shows the current Buffer cap.
- Astral's specialty is now Spell Sculptor, replacing Practice Makes Perfect.
  When his single-target damage spell destroys its target, part of the excess
  damage strikes the nearest other enemy stack, which applies its normal magic
  defenses. His own area, chain and global damage spells deal less damage to his
  creatures. Both effects are 10% at hero level 1, +2% per further level, up to
  50%. Each cast of a Double Cast spills separately. New Astrals start with Magic
  Arrow instead of Phantom Army. Saved games keep the specialty and starting
  spell they captured.
- In a new game every hero lists the Faction Skill first among the starting
  Skills; Nagash, for example, shows Necromancy before Sorcery. Saved heroes keep
  their order.
- Vokial, Ignatius, Pyre, Fafner, Lorelei, Arlach, Synca, Bron and Oris now
  show the icon made for their current specialty in the hero window, instead of
  an older or original icon.
- Computer turns no longer show "Server problem: … has to answer queries". After
  a battle, an AI hero's level-up now arrives before the AI acts again, so its
  next move, purchase or end of turn is not refused. Computer heroes now finish
  the routes they used to abandon at that point. Computer turns take somewhat
  longer because of that extra work, not because each action got slower.
- The battle AI no longer repeats a hero spell the game refuses. A refused
  spell used to stall an AI-only battle for hours.
- The battle AI no longer skips its hero's spells against Mindtap heroes.
- A game in which only computer players take part no longer crashes when a
  defeated monster fades out after a battle.
- The launcher keeps the ten most recent earlier client logs in
  `previous-logs`, so a past session's log survives the next launch.
- A battle in which no stack falls and neither army loses at least 1% more of
  its health than its lowest point so far ends after 30 such rounds in a row:
  the attacker retreats as if it had chosen to. From the 25th such round the
  combat log counts down the rounds that remain. Two stacks whose First Aid
  Tents healed every blow could otherwise fight forever.
- Watching a battle between computer players no longer crashes the game the
  moment the battle ends.
- Saves use format 1180. Supported saves in formats 1164 through 1174 and 1176
  through 1180 load with their captured rules. A battle saved by an earlier
  build starts counting stalled rounds at its next round.

## 0.94.0-beta.11

Conflux heroes receive revised specialties and starting profiles.

- Aenain's Storm Herald makes Air Elementals shooters and chains Air and Storm Elemental shots through enemy stacks. Ciele's Avlee's Gift strengthens Pixies and Sprites. Inteus's Child of Flame gives Firebirds Rebirth and improves the Phoenix share.
- Brissa's Battle-Tested grants permanent Spell Power after victories within a hero-level cap. Gelare's Wise Benefactor grants Gold for newly learned spells, and Grindan's Gold Nose improves Gold piles.
- Luna's Wall of Flame extends Fire Wall and improves its Spell Power damage. Labetha's Earthsinger strengthens Earthquake and Quicksand and keeps victims in her Quicksand longer.
- Earthshaper, Stonecaller, Undertow, Rising Tide and Living Inferno receive their accepted scaling. Prismatic Screen, Prismatic Vanguard and Emberbrand use their accepted coefficients.
- Kalt starts with Magma Weapons, Fiur with Pursuit, Inteus with Elemental Conduit, Ciele with Cryomancer, Brissa with Stormcaller, Gelare with Scholar and Grindan with Supervisor.
- Brissa starts with Lightning Bolt, Ciele with Ice Bolt, Labetha with Earthquake, Inteus with Fireball and Aenain with Regeneration.
- The attack preview includes Storm Herald's chained shots.
- Quicksand holds a stack only when it enters the Quicksand. Waiting, defending, shooting or casting while standing in it no longer holds the stack again.
- When a stack's turn starts with an effect such as Fire Wall damage, the stack receives control only after that effect resolves. A stack the effect destroys does not take the turn.
- Saves use format 1176. Supported older saves retain their captured specialties and start the new Conflux progression at zero.

## 0.94.0-beta.10

Fortress heroes receive revised specialties and starting profiles.

- Tazar's Holdout strengthens Bulwark of the Mire protection for Defending stacks. Alkin's Stone Gaze improves native Death Stare, replacing Iron Hide.
- Wystan's Marsh Sharpshooter adds ranged damage to the existing range advantage. Drakon's Gnoll Harriers and retained creature specialties receive their accepted scaling.
- Mirlanda's Withering Hex strengthens Frailty and extends it at half strength to adjacent enemies. Merist's Hydra Keeper heals Hydra stacks each round, restoring creatures within their starting count.
- Voy's Wind Witch gives her creatures combat Speed and improves her sea Movement. Verdish's Mending restores part of her living army's losses after victory. Tiva's Diligent Student adds permanent Knowledge on level-up.
- Rosic starts with Mysticism, Voy with Heavenly Gale and Merist with Regeneration. Swamp Seer and Herbal Surgeon are retired from new captures, with historical captured rules retained.

## 0.94.0-beta.9

Stronghold heroes receive revised specialties and starting profiles.

- Yog gains Staffbreaker. Enemy hero spells build stacks that strengthen his next Order's attribute-derived effects. Staffbreaker uses the owner-supplied axe-and-staff icon.
- Crag Hack's Battle Hungry begins combat with Bloodrage charges. Dessa's Vendetta marks stacks that kill her creatures, and Terek's Strongman strengthens Behemoths and Ancient Behemoths.
- Gundula's Victor's Momentum rewards a victory with extra damage in her next combat. Saurug's Spoils of Rage earns Gems from enemy stacks destroyed in a won combat.
- Krellion's Ogre Bulwark becomes Prizefighter's Roar, reaching Expert Bloodlust at level 10. Vey gains shared spell charges with level, and Shiva's Storm Wings receives its accepted scaling.
- Oris's Spirit Teacher improves Mentor's award to other heroes. The specialty's Learning bonus is retired from new captures.
- Jabarkas starts with Bloodrage, Offense and Spearhead. Dessa starts with Bloodrage, Offense and Pursuit. Vey takes Rally, Terek takes Tactics and Confusion, and Zubin takes Pyromancer.
- Dessa's biography now consistently uses her authored female identity.

## 0.94.0-beta.8

Dungeon heroes receive revised specialties and starting profiles.

- Lorelei's Feathered Feint opens attacks without retaliation for other friendly stacks. Ajit's Mutated Brood turns Beholders into flying melee fighters with Reach. Synca's Toxic Sting gains its accepted level scaling.
- Arlach's Siege Sapper strengthens his Ballista's defense penetration and Catapult's structural damage. Gunnar's Running Start turns remaining adventure Movement into a first-round combat advantage.
- Damacon's Gold Sniffer improves weekly Water Wheel, Mystical Garden and Windmill rewards. Sephinroth's Crystallized Mana grants Crystal from net Mana spent in combat.
- Alamar's Plaguebearer, Jeddite's Soul Binder, Geon's Mindtap, Deemer's Stonefall and Darkstorn's Iron and Shadow replace their preceding specialties. Their specialty help displays current values and growth.
- Alamar starts with Plague, Jeddite with Soul Chain and Deemer with Land Mine. Jaegar starts with Mysticism, Darkstorn with Intelligence and Lorelei with Scouting.
- Saves use format 1171. Supported older saves retain their captured specialties and initialize the new combat snapshots and refund counter to zero.

## 0.94.0-beta.7

Necropolis heroes receive revised specialties and level scaling.

- Nagash's Hoarded Power stores fixed Mana recovery that would overflow his maximum as Buffer, within a level-scaled cap. Refilling to maximum grants no Buffer.
- Clavius's Lord of the Crypts increases weekly Skeleton growth while he stewards a Necropolis town.
- Septienna's Residual Life turns spell damage into Buffer. Aislinn's Earthbound Drain strengthens Life Drain, which replaces Meteor Shower in her starting spellbook.
- Thant's Eternal Servitude keeps part of Re-animate's restored creatures after combat if their stack survives. Xsi's Unyielding Bones protects her army from physical damage.
- Vokial's Blood Scent cap, Vidomina's temporary Ghost harvest and Seth's Royal Mummy recruitment discount now scale with hero level.
- Nagash starts with Soul Drinker, Seth with Historian, Vidomina with Death March and Aislinn with Concentration.

## 0.94.0-beta.6

Inferno heroes receive revised specialties and level scaling.

- Octavia gains Cutpurse, stealing part of a defeated enemy hero's treasury. Calid gains Sulfur Sense, finding extra Sulfur with each resource pile.
- Xyron gains Kindling, building power through consecutive Fire spells. Olema opens combat with Frailty on the strongest enemy stacks.
- Ash's Bloodfire protects friendly stacks throughout her Fireball area and grants Attack for two rounds. Xarfax's Burn Away strips recent beneficial spell effects from enemies hit by his Fireball.
- Pyre's Hellfire Battery converts a level-scaled share of her Ballista's damage into Fire magical damage. It retains one shot and one total damage budget.
- Fiona, Rashka, Marius, Calh, Nymus and Ignatius retain their specialties with the accepted level scaling. Ayden, Axsis and Zydar retain their existing specialties.
- Xarfax starts with Hellfire Arrival, giving him a distinct opening profile from Xyron's Pyromancer.

## 0.94.0-beta.5

Day's March: troops keep the share of the day's march they have left, so
passing an army from hero to hero no longer carries it further in one day.

- **Day's March ends hero chaining.** Troops now remember how much of the day's
  march they have left. When a hero moves, his troops keep only the share of
  his daily movement he has left. A hero who takes troops can move at most the
  share of his own day that those troops have left: if they have 25% of
  today's march left, he keeps at most 25% of his daily movement. Handing an
  army from hero to hero in one day no longer carries it further.
  - The hero who gives the troops keeps his movement. A hero can leave marched
    troops behind to stay unaffected.
  - Troops that have not marched today (newly recruited, waiting in a town all
    day or just joined) have their whole march left. Every stack's march is
    full again at the start of each day. Artifacts, spells and war machines
    have no march.
  - Troops left in a town or garrison keep their march left; the next hero who
    takes them the same day is limited too. Merging keeps the smaller march
    left; splitting a stack copies it.
  - The exchange window warns you before a transfer would lower a hero's
    movement, for example "These troops have 25% of today's march left. Gem
    will have 450 movement left (was 1800)." In the exchange window, the hero
    screen and a town's garrison, a stack that has marched shows a movement
    bar on its left edge, and pointing at it adds "25% of today's march left"
    to the status bar text.
  - A hero dismissed after marching no longer comes back from the tavern the
    same day with his movement restored. Skeletons made in the Skeleton
    Transformer keep the march left of the troops they were.
  - The AI plans its exchanges with the same rule, prefers fresh troops, and
    does not move marched troops into a main hero when that would leave him
    almost unable to move.
  - Saved games keep working: their troops start with a full day's march, and
    the rule applies from the next move.

## 0.94.0-beta.4

Castle prayers move into the spellbook, a new Warcasting Skill arrives,
Academy's heroes get their revised specialties, and quick combat and computer
turns are faster.

- **Castle prayers without the extra window**: when a Castle hero with Chosen
  Prayers issues an Order, the spellbook opens on its Prayers bookmark. Pick a
  prayer, then click the stack that receives it on the battlefield. You can
  now skip the prayer; the Order still goes out: closing the book,
  right-clicking or pressing Escape issues it without a prayer. Loynis's
  Sermon works the same way after a Light spell.
- **A smaller level-up window**: the four advancement offers no longer show a
  small scrolling description at the bottom. Right-click an offer or a perk
  to read its full description.
- **The old Warcasting is now called Spell-Forge.** Only its name changes:
  Arcane Inspiration, Spellward, Spellshock and its other perks work as before,
  and heroes who already have it keep it under the new name.
- **New Skill: Warcasting** (new games; all heroes can learn it):
  - Your Orders are stronger on friendly stacks that already carry one of your
    beneficial spells: +20% of the Order's effect at Basic, +35% at Advanced,
    +50% at Expert. Such stacks are *warcast* for that Order. This is checked
    when you issue the Order; a later Dispel does not weaken it.
  - Durations, targets and Morale do not change, and the usual caps still
    apply. Focus Fire! warcasts all its shooters when the chosen enemy carries
    one of your hostile spells.
  - Basic perks: **Field Enchanter** (your beneficial spells cost 2 less Mana
    on a stack under one of your Orders), **Kindled Edge** (warcast stacks deal
    5% more damage while the Order lasts), **Commander's Meditation** (an Order
    that warcasts a stack restores 3 Mana, once per round) and **Layered
    Enchantment** (+10 points on stacks carrying two or more of your spells).
  - Advanced perks: **Sustaining Command** (your spells on warcast stacks that
    would end this round last one more round, once per spell), **Opening**
    (enemies hit by warcast stacks are Exposed until the end of the next round
    and take 20% more damage from your spells), **Warded Ranks** (warcast
    stacks take 15% less magical damage) and **Enchanted Steel** (warcast
    stacks ignore 15% of the target's Defense).
  - Expert perks: **Grand Convergence** (+15 points: 35%, 50% or 65%) and
    **Unbroken Command** (an Order stays on its warcast stacks until each
    finishes its next activation).
  - Heroes whose class is balanced between might and magic are offered it most
    often (Alchemists, Battle Mages and Planeswalkers most of all); every class
    can get it. No hero starts with it.
  - The combat log says how much Warcasting strengthened each Order. The AI
    counts the bonus when it picks Orders.
- Fixed the battle AI falling one move behind after one of its moves was
  refused: for the rest of that combat it worked out every move twice and had
  every other one refused, which slowed quick combat.
- Quick combat is faster in battles with Galthran, Ryland, Charna, Vey or
  Pasis: the battle AI no longer works out their aura specialties from scratch
  for every stack it considers. Its choices do not change.
- Quick combat is faster in every battle, and most against those aura heroes:
  the battle AI remembers each stack's most-asked answers, such as whether it
  is hypnotised or frozen and its maximum health, until something about that
  stack changes. Its choices do not change.
- **Faster computer turns in long games**: the computer players plan routes
  faster once heroes can fly or walk on water. The check for dug holes, the
  Warfare rule values and the flight-barrier rules are now read once per route
  search instead of at every step; their decisions are unchanged. The game log
  no longer records the computer players' most detailed (trace) messages; add
  `{ "domain" : "ai", "level" : "trace" }` to `logging.loggers` in
  `settings.json` to get them back.
- **Q works during the battle intro**: pressing Q while the intro music plays
  ends the intro and asks at once whether to end the battle with autocombat.
  If the enemy moves first, autocombat takes over at your first turn, without a
  second press.
- **Academy's heroes get their revised specialties** (new games; games already
  started keep the old ones):
  - **Neela, Hardened:** each time one of her stacks is hit, it takes 5% less
    damage from later hits until it next acts, up to 10% (20% at higher
    levels).
  - **Rissa, Spoils of Alchemy:** after each combat she wins, she gains Mercury
    for the enemy creatures destroyed (up to 10 per combat), instead of 1
    Mercury a day.
  - **Astral, Practice Makes Perfect:** each spell he casts in combat becomes
    1% stronger for him for good, up to 2% per hero level for each spell.
  - **Aine, Wellspring of Wealth:** each morning she gains Gold for the Mana
    she still holds (x1.5, up to x3 at level 20), instead of 350 Gold a day.
    Mana spent in battle is income lost.
  - **Solmyr, Storm Lord:** he starts with Lightning Bolt and learns Chain
    Lightning at level 10. Both deal more damage as he levels. Master Chain
    Lightning is retired.
  - **Fafner, Serpent's Embrace:** his Nagas also deal more damage to the
    targets they hold.
  - **Josephine, Gold Standard:** upgrading Iron Golems into Gold Golems costs
    her less as she levels.
  - **Halon, Nullifying Shot:** his Magi's shots may dispel the target's
    positive magic, as Theodorus's did. He no longer has an extra Double Cast
    use.
  - **Theodorus, Inexhaustible Knowledge:** from the second round of each
    combat he regains 4% of his maximum Mana every round (more as he levels).
    He has a new biography.
  - **Cyra, Focus Magic:** her Focus Magic bonus grows as she levels.
  - **Thane, Sage of the Ages:** +2 Spell Power and +2 Knowledge each time he
    gains a level (was +1 and +1).
  - Theodorus now starts with Mana Siphon, so no two Academy heroes share the
    same start.
  - The AI uses the new Academy specialties.
- The Academy Town Hall shows the new blacksmith and Golem Factory pictures,
  matching the animated buildings.

## 0.94.0-beta.3

Fixes the Windows launcher of Beta 1 and Beta 2, which stopped before opening
its window. Windows players on those betas must download Beta 3 once; the
in-launcher update can't run while the window doesn't open.

## 0.94.0-beta.2

Sylvan Tactics becomes Ambush, and the skill, perk and spell windows tell you
more.

- **Sylvan Tactics becomes Ambush** (new games; games already started keep
  their Sylvan Tactics):
  - A friendly stack that Waits hides in ambush when a hiding place is free:
    one per round at Basic, two at Advanced, three at Expert. Ranged attacks,
    Overwatch and hostile single-target spells cannot pick a hidden stack.
    Melee can still attack it, and area spells still hit it.
  - A stack cannot hide two rounds in a row, or after it was attacked or
    damaged that round. Hiding ends when the stack acts, attacks, is attacked,
    damaged or moved, and at the end of the round.
  - When the hidden stack acts, its first attack is an **Ambush strike** if
    the target walked closer to it this round.
  - Patient Hunter gives +15% after Waiting and +30% on an Ambush strike.
    Hunting Pack gives Rampart creatures +15% against an enemy hit by an
    Ambush strike, this round and the next. Dappled Cover cuts ranged damage by
    25% for a Waiting stack that did not hide.
  - New perks: **Forest Cover** (one more hiding place, beside an obstacle or
    wall), **Startle** (the victim of an Ambush strike retaliates at half
    damage) and **Apex Predator** (+25% on Ambush strikes). They replace Quick
    Redeployment, Kindred Flame and Ancient Accord.
  - Ivor's Elves keep Forest Ambush and use no hiding place; they can make an
    Ambush strike every other round.
  - The Wait button shows an ambush version when Waiting would hide the stack,
    and says how many hiding places are left. The creature window shows
    Concealed and Ambush strike ready.
  - A hidden stack keeps its own colours but looks faded under a green veil
    on the battlefield. Ivor's hidden Elves look the same.
  - The AI uses Ambush, and never shoots or casts single-target spells at a
    hidden stack.
- The class skill odds window shows each skill and its share on the leather
  background. Left-click a skill to open its perks, as for a learned skill in
  the hero window.
- The perk window is reworked:
  - Each column starts with the skill's Basic, Advanced and Expert effect.
  - Perks the hero has learned have a gold frame and a gold name.
  - The window fits its content, without an empty band at the bottom.
  - Clicking a perk still explains it, including why it is locked.
- Mage Guild scrolls show a small school emblem under each spell; a spell of
  two schools shows both.
- Right-clicking a spell names its element when it has one, for example
  "Element: Fire".
- The game's log file now starts by naming New Horizons and its version, which
  helps with bug reports.
- Behind the scenes, the old Lua reference copies of the game rules are
  retired, and the Windows build and tests are fixed.

## 0.94.0-beta.1

Rampart's heroes get their revised specialties.

- New Rampart specialties:
  - **Jenova, Patroness:** the first time each week she enters each of your
    towns, she collects part of that town's daily income.
  - **Mephala, Use the Ground:** her stacks standing next to an obstacle, a
    wall or a closed gate take less physical damage.
  - **Kyrre, Elusive:** she can move next to neutral guards without being
    attacked (Core guards at first, Elite from level 10, Champion from level
    20). Stepping onto a guard still starts the fight.
  - **Coronius, Giant-Slayer:** his creatures deal more damage to targets of a
    higher rank, and his Holy Wrath hits higher-ranked targets harder.
  - **Uland, Living Remedy:** his Cure also gives the target Regeneration for
    2 rounds.
  - **Gem, Sorceress of Enroth:** her first spell each combat costs no Mana,
    up to a spell level that rises with her level.
  - **Alagar, Brittle:** his Ice Bolt and Frost Ring end the target's Defend;
    until it next acts it cannot Defend and takes more physical damage.
  - **Melodia, Against the Odds:** against a stronger army, her stacks gain
    Luck for the combat.
  - **Aeris, Perfect Mount:** Pegasi take less magical damage, and are immune
    from level 20.
  - **Ryland, Treantmoot:** his Dendroids also take less physical damage.
  - **Ivor, Forest Ambush:** the shot from hiding deals more damage as he
    levels.
- Aeris now starts with Fleetfoot and Clancy with Hunting Pack.
- The AI uses the new Rampart specialties.
- Adelaide's Frost Mantle no longer chills an enemy immune to Frost Ring, and
  an empty ring centred on such a stack can no longer be cast.
- The launcher:
  - A Beta package now opens on the Beta track with its own saves. The first
    Beta start copies your saves into the Beta profile; your stable saves are
    not moved or changed.
  - The Beta track offers only betas, never a Stable release.
  - Windows: the Version track list and the What's new scroll bars are dark.
- The hero window:
  - Under the class name it shows the class's Might/Magic balance.
  - Leadership, Mana, Regen, Movement and Vision share one row.
  - "Experience" is spelled correctly on every install.
- Close and Cancel buttons in New Horizons windows use the original Heroes III
  buttons.
- Academy's town screen comes alive: the blacksmith's drawbridge door, windmill
  sails, smoke and window glow, the Workshop's turning wheel, the Grail's
  swaying airship and the Golem Factory's pumps, cogwheel, chain, gears and
  steam now animate. Their hover outlines and click areas follow the moving
  parts.
- Painted icons replace the flat creature ability, quick save/load, hero
  growth and artillery icons. Frost Mantle, Brittle and Living Remedy have
  their own status icons.
- Fixes:
  - The game's data (JSON) reader no longer reads past the end of its input.
  - Damaged or mismatched saved data is rejected with an error instead of
    being misread.
  - Computer opponents no longer keep sending moves after a refused one, which
    made them abandon their route in AI-only games.
  - Several internal checks that could stop the game on malformed data now
    reject the data instead.
- Games saved in 0.92.x, 0.93.0 and 0.93.1 load and keep their original rules,
  so Rampart heroes in those games keep their old specialties. The new
  specialties apply to new games.

## 0.93.1 Beta

Castle's heroes get their revised specialties and starts.

- New Castle specialties:
  - **Orrin, Volley Command:** issuing Focus Fire! makes every ready friendly
    shooter fire one shot at the target.
  - **Adela, Benediction of Arms:** a stack she has Blessed also receives the
    prayer of her next Order.
  - **Adelaide, Frost Mantle:** Frost Ring centred on a friendly stack cloaks
    it, returning cold damage to melee attackers and slowing them; centred on
    an enemy, it chills it.
  - **Cuthbert, Pariah:** −2 Morale for his army, stronger Shadow spells, and
    a Shadow spell learned with every Light spell.
  - **Sanya, Quick Study:** she may cast once any spell another hero cast in
    the combat.
  - **Loynis, Sermon:** each Light spell he casts also grants a Consecrated
    Arms prayer.
  - **Sylvia, Forced March:** extra movement on the first day of each week, at
    −1 Morale in her next combat.
  - **Lord Haart, Well Connected:** cheaper creature recruitment for his army.
  - **Caitlin, Alms of the Faithful:** taking the experience at a treasure
    chest also gives part of the declined gold.
  - **Edric, Aerial Supremacy:** Griffins counter ranged attacks at any range.
- Specialty values now grow with hero level as listed, and twelve more existing
  creature specialties are active.
- Fixed Thunar's Earth Elementals never shooting on Windows (Vey's and
  Josephine's specialties had the same fault). Windows 0.93.0 saves regain the
  missing specialty when loaded.
- Fixed the battle AI stopping with an error in battles with Moandor's Grave
  Dust, and a broken forecast can no longer end a battle.
- The AI uses Orrin's volley, Adelaide's Frost Mantle, Adela's Benediction,
  Loynis's Sermon and Sanya's copies.
- The launcher's update check no longer times out after 5 seconds; Play is
  available during a check; each launcher session writes a log
  (`%LOCALAPPDATA%\HeroesIII-NewHorizons\logs\launcher.log` on Windows,
  `~/.local/state/new-horizons/launcher.log` on Linux). If your current
  launcher still reports "Update check timed out", try the check again or
  download this release manually.
- The Windows launcher has the same modern look as the Linux one.
- Several "works by luck" bugs found by a code-wide sweep are fixed.
- Games saved in 0.92.x and 0.93.0 load and keep their original rules.

## 0.93.0 Beta

The first Beta release: choose **Beta** as the launcher's Version track to play
it beside the stable game, with its own saves and settings.

- Academy's Metamagic has Double Cast: after casting with the Hero Action, the
  hero may cast a second, different combat spell at its normal Mana cost. Uses
  per combat depend on rank, and all ten Metamagic perks are new. Halon starts
  with Formula Reserve, and his Spellweaver specialty gives one extra use.
- Castle's Consecrated Arms Orders grant one prayer you choose to one stack you
  choose, picked when the Order is issued. Faith is Spell Power plus Knowledge.
- Sylvan Tactics 4.1: Hunting Pack gives +15% damage against stacks that have
  not acted this round; Dappled Cover gives 20% ranged protection after moving
  at least 3 hexes; Quick Redeployment gives +2 Initiative after a retaliation.
- The AI uses double casts, chooses prayers and accounts for the new Sylvan
  Tactics effects.
- The launcher has a **What's new** button showing the notes for the installed
  and offered versions.
- Fixed computer opponents occasionally freezing the game after a battle that
  gave their hero a level.
- Games saved in 0.92.x load and keep their original rules.

## 0.92.8 Early Access

- Fixed computer opponents occasionally freezing the game after a battle that
  gave their hero a level.
- Linux: after installing a first Beta, the launcher now enables Play right
  away instead of requiring the Version track to be switched off and on.
- No gameplay changes.

## 0.92.7 Early Access

- Installations made before 0.92.6 now pick up the current launcher: after one
  game started from the updated version, the next start shows the Version track
  (Stable or Beta). The previous launcher is kept as a backup, and the game
  starts normally if the launcher cannot be replaced.
- No gameplay changes.

## 0.92.6 Early Access

- The Windows and Linux launchers have a Version track: Stable or Beta. Beta
  installs experimental releases beside the stable version and plays them with
  separate saves and settings; switching back leaves stable untouched.
- The launcher now hands over to the launcher inside the newest installed
  update, so later launcher improvements arrive with ordinary updates.
- No gameplay changes.

## 0.92.5 Early Access

- The creature inspector shows Elemental Attunement damage beside base damage,
  for example 7 - 10 (8.4 - 12), with per-creature help.
- A Leadership Efficiency row below Leadership Cost explains full-damage
  capacity and the damage contributed by creatures beyond it. The hero's
  Leadership tooltip uses the same wording.
- Repeated Spell Vulnerability, Hatred, Spell Immunity and on-hit spell
  abilities share one card each.
- Active effects beyond the eighth icon appear behind a +N slot instead of
  being hidden. Spell help lists the effect's actual current values.
- Every ability card has full right-click text. Creature spell uses read as
  Casts, and shots and casts show remaining/total.
- Sylvan Tactics statuses show their perk icons and timing.
- Mercenary Captain training names the recruiting hero and remaining combats.
- The Recent-turn replay option no longer overlaps the pause-menu buttons.

## 0.92.4 Early Access

- The Windows and Linux launchers show first-run setup and artwork preparation
  progress. They can check for and install matching game updates.
- Faster Quick Combat reuses damage estimates when the active battle state
  permits it and evaluates the three most promising approaches to distant targets.
- Fixed crashes when a unit has Bind and in several other bonus checks.
- Interrupted artwork preparation can be retried on the next launch.
- Canceling artwork preparation or closing the Linux launcher during startup
  retains the log and allows the game to start normally on the next launch.
- Fixed a Linux image-scaling crash when the X11 display disconnects.
- Vidomina pays the normal Wight-to-Wraith upgrade price to convert each
  Wraith into a Ghost. Soul Harvest shows the Resurrection animation on the
  growing Ghost stack and plays the Vampire Lord's drain sound.
- Fixed Consecrated Arms granting an unintended follow-up spell or Order.
- Supported 1164 saves keep their captured rules.

## 0.92.3 Early Access

- Arcane Overflow recognizes ordinary hex-targeted spells, including Ice
  Bolt. Spells with projectiles launch their spill from the defeated stack.
- Town income opens Marketplace or Town Administration. Press S for
  administration. Accepted steward changes refresh projected daily Gold.
  The Town Hall's separate Steward button is retired.
- The Castle faction preview lists Swordsmen before Griffins, matching
  the town's construction order.
- Halon starts with Unraveling Magic and Dispel.
- Living Armor rises from blue bones and uses an aetheric portrait backdrop.
- Prayer and Order status cards show their own icons. Active Orders sit
  beneath the creature portrait. The Prayers page shows Faith once.
- Creature ability cards have new icons and use matching spell artwork
  for innate casts and spell effects triggered by attacks.

## 0.92.2 Early Access

- Fresh default heroes start with a spellbook, two Basic Skills and one
  authored Basic perk. Existing saves retain their captured starting rules.
- Castle spellbooks include a Prayers bookmark with the six automatic
  Consecrated Arms effects. Order feedback identifies the recipient and
  plays the prayer animation. The bookmark serves as a reference.
- Metamagic Overflow shows the follow-up spell impact. Focus Magic has a
  casting animation and a blue projectile. Force Lance has a blue icon and
  a new impact sound.
- Adds unique icons for all Consecrated Arms and Metamagic perks, new artwork
  for the three Metamagic ranks, and a new Forced Recall icon.

## 0.92.1 Early Access

- Corrects perk progression to one Basic, one Advanced and one Expert perk per
  Skill. Fresh default heroes have two Basic Skills and no perks. Skill ranks
  and perks remain separate level-up advancements.
- Simplifies the four-offer level-up display and confirms a perk with one click.
- Gives 11 skills distinct Basic, Advanced and Expert illustrations and updates
  the matching hero specialty icons.
- Revises Sorcery and Academy Metamagic, including Focus Magic, Forced Recall
  and Force Lance. Retires Counterspell and the previous time-stasis mechanics.
- Replaces Divine Mandate with Consecrated Arms. Issuing an Order grants a
  prayer to its recipients, with effects that scale with the hero's Faith.
- Removes the Conflux Vault of Ashes and its additional Fire Elemental growth.
- Compiles captured rules for battle and spell evaluation. The release uses the
  faster reference forecast. The compact forecast is available in test builds.

Start a new game in 0.92.1. The current save format is **1164**. Earlier saves
are rejected without changing the saved files.

## 0.92.0 Early Access

This initial package was withdrawn because its perk progression did not match
the intended rules. The following records that package's scope.

- Four fixed weighted offers grant one Skill or perk advancement per level.
  A perk offer opens its Skill’s complete currently eligible pool; each Skill
  holds at most three perks, with accessible earlier tiers remaining available
  under their rank and perk prerequisites. External Skill teaching grants no
  automatic perk; fresh default heroes retain their authored starting perks.
- Revises the ten Estates perks around location rewards, kingdom production,
  defended mines, remote stewards and shared purchase quotes. Rank income
  remains 125/250/500 Gold.

- Mixes Sylvan Tactics activation and Waiting perks with Hunting Pack, Evergreen
  Blessings, Kindred Flame and Ancient Accord. Perfect Moment and the rank
  Initiative bonuses remain. Existing games retain their captured perk effects.

- Hardens AI turn recovery, exhausted level-up handling and battle strength
  calculations for large stacks. Initial autofight work is owned and drained
  during battle changes, replay and shutdown rather than left detached.

- Corrects count-dependent creature bonuses at battle initialization. Galthran's
  Bone Formation now uses the completed stack count before the first action;
  its physical Defense bonus remains separate from percentage protection.
- Creature inspection distinguishes Physical Protection, Magical Protection
  and Magical Resistance. Magical Protection shows the common reduction for
  spells and ordinary magical creature attacks; conditional spell protection
  remains separate from this baseline and from resistance chance.
- The hero screen shows the captured per-level Movement gain beside current
  and maximum Movement, using the same green growth display as attributes.

Save format is **1161**, with minimum supported format **1159**. Supported
historical saves retain their captured progression, pending choices and Estates
rules. A new game is still required when upgrading from 0.90 or earlier; older
files are rejected without conversion or modification.

The withdrawn package is unavailable for download.

## 0.91.2 Early Access

- Fresh default starts for all 163 registered heroes, including campaign and
  portrait heroes, have two distinct Basic Skills and one Basic perk for each. Astral
  starts with Spellcraft/Concentration and Metamagic/Lingering Magic; Seth
  retains Grave Knowledge and Eagle Eye. Existing saves and authored scenario
  advancement remain intact. Later ranks offer the complete eligible perk tier.

- Seth's Ancient Oaths offers Royal Mummies only while he visits or garrisons
  an owned Necropolis with an upgraded Tomb of Souls. Royal Mummies share its
  Wraith stock; ordinary Wight/Wraith recruitment, costs and existing Mummies
  remain unchanged. Existing Mummies can still upgrade to Royal Mummies there.

- Hero initialization and saving reuse a validated perk catalogue within each operation,
  avoiding repeated full-catalogue scans while preserving admission checks.
- The first day retains setup packets in one replay chapter, avoiding a
  redundant full-world snapshot on both the simulation and client sides.
- Adventure maps use upstream VCMI's direct GPU composition where supported,
  with the existing layered rendering available for other views.
- Water and Ice Elementals use the corrected portrait backgrounds and indexed
  battle animations, preserving their colors during selection highlighting.
- Windows adds `Setup.exe` beside the game executable for manually selecting
  the original Heroes III asset folder again.

Extract the entire Windows ZIP into a new folder. Run `new-horizons.exe`, or use
`Setup.exe` to select the original Heroes III assets manually. See the
[Windows installation guide](players/Installation_Windows.md) and the
[0.91.2 downloads, checksums and corresponding sources](https://github.com/thegandalf196/new-horizons/releases/tag/v0.91.2).

## 0.91.1 Early Access

- Integrates the Conflux artwork omitted from 0.91: Pasis is now
  displayed as **Veyra** and Monere as **Orun**, with their approved biographies
  and portraits. Fiur, Lacus and Kalt receive their approved portraits.
- Replaces Water and Ice Elemental battle animations, adventure sprites,
  portraits and map attack artwork. Includes the approved Ice projectile art
  and alignment metadata while retaining its current melee role and abilities.
- Adds the aged, bloodied-linen Mummy artwork across battle animations, map
  sprites and portraits. Royal Mummy artwork and both creatures' rules are unchanged.
- Level-up offers place a weighted existing-Skill upgrade on the left and a
  weighted new Skill on the right whenever those choices are available.
- All standard heroes begin with fitting perks for their starting Skill ranks,
  without an opening perk-selection prompt. Seth begins with Grave Knowledge
  and Eagle Eye. Later Skill ranks still offer the complete eligible perk tier.
- Heroes gain one additional daily Movement point per level after the first,
  added after Logistics. Gaining a level does not refill remaining Movement.
- Reworks Sylvan Tactics around the Rampart army: Hunting Pack, Dwarven Hardiness,
  Disarming Shot, Briar Grip, Evergreen Blessings, Silver Wings, Sacred Grove,
  Kindred Flame and Ancient Accord. Perfect Moment retains its existing effect.
- Windows packages expose one launch executable at the root, with engine files
  in `runtime/`. First-run setup on Windows and Linux lets players select their
  original Heroes III assets and remembers the selection.

Save format remains **1159**, compatible with 0.91. Authored map/save hero names
and portraits retain their normal precedence over updated defaults. Existing
games retain their captured progression, Movement and Sylvan rules. Start a new
game to receive the revised defaults.

Extract the entire Windows ZIP into a new folder, then run `new-horizons.exe`.
See the [Windows installation guide](players/Installation_Windows.md) for setup.
An original Heroes III Complete installation is required; original game archives
are not included. Corresponding fork and dependency sources and SHA256 checksums
are available on the [release page](https://github.com/thegandalf196/new-horizons/releases/tag/v0.91.1).

Linux rendered checks cover the new artwork, representative Sylvan effects,
progression and save/load. Native regression evidence combines 556 distinct
passing cases across three reviewed runs; this is not a single all-green
full-suite run. Windows compilation, launcher, resource-decoder and static
package/source audits passed. Native Windows GUI and gameplay remain unverified.
Reports of uneven adventure-map movement remain under investigation.

## 0.91 Early Access

**A new game is required, including from 0.90.** Current and minimum save format
are **1159**. Older files are rejected before payload loading and remain unchanged;
use their matching older build to continue them. Development source, published
release assets and promoted playable snapshots are separate identities.

- **Seth** replaces Nimbus's default identity. His **Ancient Oaths** specialty
  adds Mummy and Royal Mummy alternatives to a locally attended owned Necropolis
  Tomb's existing Wight/Wraith stock. Royal Mummies shoot and retain normal melee
  damage; both preserve the ordinary Mummy combat profile and Curse.
- Restores numerical **Leadership**, derived from each class's actual Attack and
  Defense growth, across all 18 classes.
- Retires persistent army Command, slot-tier locks and repeating enhancements.
  Every hero has seven unrestricted slots and may command oversized stacks.
- **Square-root efficiency** reduces the offensive contribution of creatures
  above each stack's full-efficiency capacity. Additional creatures always add
  damage and retain full HP. The multiplier applies to direct melee, ranged and
  retaliation damage, including magical creature attacks; spells and war machines
  remain separate.
- **Authority** provides +15% / +30% / +45% effective Leadership, with ten passive
  alternatives for creature category, intrinsic shooting, faction and composition.
  Composition-sensitive perks use the permanent battle-start army and do not
  switch when stacks die or temporary creatures arrive.
- **Necromancy** restores 50% / 60% / 70% Skeleton-family Requirement discounts.
  **Lord of the Dead** replaces that discount with 90% total and grants no HP bonus.
- **Discipline** again names the +1 / +2 / +3 Morale Skill. **Warfare** retains
  battlefield Orders and the shared Spell-or-Order Hero Action, with no finite
  Command payment.
- Each acquired Skill rank immediately grants one mandatory choice from its
  complete corresponding perk tier. Starting Skills, external teachers,
  multi-rank rewards and AI heroes follow the same rule; pending choices persist.
- Keeps each Connoisseur reroll button with its corresponding Skill offer.
- Preserves the native Heroes III/VCMI XP curve and existing XP accelerators;
  this migration does not silently rebalance Learning, Prodigy or XP awards.
- Uses compact red broken-sword efficiency indicators on portraits and below
  battlefield creature counters. The default-enabled display setting is visual
  only; right-click inspection always provides detailed efficiency information.
- Adds **Retaliations**, **Physical Resistance** and **Magical Resistance** below
  Initiative in creature information. Magical Resistance shows spell-rejection
  chance, separately from magical damage reduction. Galthran's physical Defense
  bonus is included in the Defense readout, with damage-type details in its tooltip.
- Removes repeated rank labels and destination-slot text from recruitment dialogs;
  creature rank remains available in right-click information.
- Displays a lance cursor and the creature's current maximum attack distance for
  Reach. Wisps display Reach 6; approach selection follows a real clear corridor,
  including the exposed edge of doublewide targets.
- Fits full creature animations in both Conflux Fort overview layouts, preserving
  wings and other artwork previously cropped by the portrait viewport.
- Places Castle's Barracks before the Griffin Tower in construction, exchanges
  their base and upgraded building costs, and gives Core infantry earlier access
  while preserving unrelated buildings' existing Blacksmith requirements.
- Adds visual feedback to Straker's Undying restoration and Kalt's Rising Tide
  additions, using the existing Hydra regeneration and First Aid Tent effects
  without changing either specialty.
- Retains the independent Castle starting-package amendment, stock neutral counts,
  recruitment growth, Magic Arrow, Elemental Attunement and other faction rules.
- Renames Energy Elemental to **Plasma Elemental** without changing its stable ID.
- Makes Water and Ice Elementals occupy one battlefield hex and updates both Wisp portraits.

These entries describe the 0.91 rules. Compilation, native checks, rendered
acceptance, measured performance and release publication are separate gates.

## 0.90 Early Access

The published Command/Authority release requires format **1158** and a new game
from 0.89.x. It introduced persistent army-slot progression and captured
Command enhancements, universal Authority, passive Warfare and no finite Order
payment. Those army-progression mechanics are superseded in 0.91
by the Leadership migration above; existing files are not converted.

In-battle auto-resolve uses Quick Combat AI. Fast remains the default for human
Quick Combat and AI-only auto-resolved battles, with Full available in Battle
settings. Reduced search may change decisions and casualties; no universal
instant-combat timing is promised.

Fresh neutrals use 100% stock counts without Leadership calibration, while
recruitment growth remains independently 50%. The generated Castle starting
package replaces Griffins with Swordsmen except for genuine Griffin specialists.
Magic Arrow Overcharge and deterministic Elemental Attunement retain their
existing profiles; retired Reborn-stack Conflux effects are not restored.

Special thanks to **Matrix4767** for extensive discussions that helped shape
and refine the mechanics and direction of this release.

## 0.89.1 Early Access

- Auto-resolved battles now default to **Fast** combat AI for human Quick Combat
  and AI-versus-AI fights. Fast uses reduced search and can change decisions and
  casualties; it does not change combat rules.
- Adds **Quick combat AI** to the in-game Battle options. Choose **Full**
  for the reference search, which can take longer. Visible auto-fight and
  manually played battles retain their ordinary combat AI.
- This replaces the withdrawn 0.89 package. The 0.89 new-game requirement remains;
  this update introduces no additional save-format change.

## 0.89 Early Access

**A new game is required.** Older saves are not converted or rewritten; keep
backups and use the matching older version to continue those games.

- Revises 32 existing hero specialties with native creature and combat mechanics.
- Gives every fighting hero finite Command. Orders spend one Command point and
  the ordinary Hero Action; revised Command perks and Heroic Spirit provide
  passive benefits.
- Adds selectable Overcharge levels to Magic Arrow, with stronger damage and
  nonlinear Mana prices.
- Replaces Conflux Elemental Rebirth with **Elemental Attunement**: elemental
  spellcasting strengthens matching creatures already on the battlefield.
- Updates hero information and combat readouts for the revised rules.
- Reduces repeated combat-AI validation work. One controlled battle measured
  a 12.08% reduction in median quick-combat time; this is not an across-game gain.

## 0.88.2 Early Access

Published packages and platform notes are available on the
[release page](https://github.com/thegandalf196/new-horizons/releases).

**A new game is required.** Version 0.88.2 cannot load saves from 0.88.1 or
older development builds. Old save files are not converted or deleted; keep
backups and use the matching older version to continue those games.

### Skills and heroes

- **Metamagic** strengthens spells through hero points instead of target marks
  or extra spell actions. Start combat with one point, gain one each later
  round, and stop at twelve. Each point grants 1% / 2% / 3% spell effectiveness
  and Magic Penetration by rank.
- Metamagic has **ten revised perks**, including **Arcane Wellspring**, which
  starts combat with three points. Halon's **Metamagic Adept** grants one extra
  point after each spell he manually casts, within the same twelve-point cap.
- Dungeon's **Shadow Hex** grants +15% hero spell damage against flanked
  enemies. **Exposed Weakness** makes flanking melee hits add another +20%
  hero spell damage against that target until its next activation.
- Conflux's **Elemental Conduit** grants +15% hero spell damage per living
  friendly Reborn stack, including Rebirth Chain summons. **Elemental
  Cataclysm** splits magical damage equal to 20% of a fallen Reborn stack's
  maximum total HP among adjacent enemies.
- **Divine Mandate** automatically casts a useful beneficial Light spell after
  an Order, free of Mana and additional Hero Actions. Rank improves Order
  efficiency and grants one, two or three free spell triggers per combat.
- **Demonic Gating** summons temporary reinforcements of the same creature type
  instead of drawing from a reserve. Each original stack may Gate once per
  combat; ordinary reinforcements contain 30% of its current creatures and
  arrive at the start of the next round.
- Revised Gating perks include **Infernal Onslaught** (+15% attack and
  retaliation damage), **Hellstride** (+2 Speed) and **Endless Legion**
  (50% reinforcements). Gated creatures disappear after combat and cannot Gate.
- **First Blood** grants three Bloodrage increments on the first qualifying
  destruction. **Blood Scent** counts two extra increments against enemies
  below half Health.
- **Rage Through Pain** grants two personal increments when a stack first
  takes damage. **Avatar of Rage** ignores 5% Creature Defense per increment,
  up to 25%.
- **Wisdom** has ten revised perks for Mana efficiency and spell effectiveness.
  **Sage** grants +50 effective Knowledge; **Archmage** strengthens Level 4–5
  spells and their penetration.
- **Warcasting** grants friendly stacks **Arcane Inspiration** after a hero
  combat spell: +5% / +10% / +15% attack and retaliation damage until the next
  combat round. New perks develop its protection, penetration and retaliation.
- **Learning** expands Scholar and Eagle Eye to all eligible spells.
  **Connoisseur** rerolls one offered secondary Skill once at each level-up;
  **Prodigy** grants three normal level-ups.
- **Duel Lessons** grants 10% of a defeated enemy hero's **total Experience**,
  rounded down. Philosopher adds 25 percentage points to Learning's XP bonus.
- **Estates** keeps its 125 / 250 / 500 daily Gold income, with revised resource
  income, recipient-hero recruitment discounts, building discounts and weekly
  Rogue guards for owned mines.
- Halon starts with **Arcane Valor**. Saurug, Sephinroth, Rissa, Calid and Grindan
  start with **Prosperity**; their other specialties remain unchanged.
- Nimbus, Sanya and Geon retain their Learning XP scaling; their extra-spell
  bonuses are removed. Thane's **Sage of the Ages** remains a separate level-up
  specialty from Wisdom's Sage and the retired Learning Sage.
- In new games, **Fafner and Cyra** start with **Focus Magic** instead of the
  retired Haste spell; Haste is excluded from current hero spell access.
- **Zubin** becomes a Havoc Fireball specialist, starting with Fireball,
  Basic Havoc Magic, Bloodrage and Pyromancer.

### Combat and interface

- Skill, perk, spell, Order and hero-specialty descriptions state their effects
  in plain language. An **i** control in persistent help windows opens the
  detailed formulas and interactions.
- The hero screen has a **Temporary Effects** view and new information and
  hourglass buttons, with clearer information-panel layout.
- Experimental neutral-army calibration considers Leadership and available
  troops instead of relying solely on a flat size multiplier. The adjustable
  neutral-size slider defaults to **100% of the calibrated counts**; independent
  recruitment growth remains **50%**.
- Combat AI reuses equivalent damage and spell calculations while preserving
  its tactical scoring and legal actions. Some battles and AI turns remain
  slow.
- Spell previews retain hero-adjusted values, and magical damage-protection
  tooltips display their percentage correctly.

Further creature-specialist reworks are reserved for **0.88.3**. Detailed perk
and spell rules belong in the
[player wiki](https://github.com/thegandalf196/new-horizons/wiki/Home).

Balance and selected artwork remain provisional.

## 0.88.1 Early Access

### Heroes and army pacing

- Adds new specialties for **34 creature-specialist heroes**. These include
  Valeska's full-strength Archer melee, Wystan's long-range Lizardman shooting,
  Dace's stronger Minotaur retaliation, Ryland's Dendroid defense aura, and
  distinct maintenance, war-machine and attack-sequence specialties.
- Restores the earlier starting Leadership values, reversing the 0.87.1
  increase. Per-level Leadership and independent capacity for each army slot
  retain their existing rules.
- New scenarios default to **50% neutral army size** and **50% recruitment
  growth**. A new-game slider lets you choose neutral army size independently
  of recruitment. Recruitment growth rounds up after its ordinary modifiers;
  existing armies and recruitment stock retain their counts.
- Updates supported adventure-map Primary Attribute rewards to match the new
  attribute scale. Creature-bank troop rewards handle Leadership limits and
  full armies while retaining eligible unclaimed troops.
- Iona's **Wheel of Fortune** gives her Genies and Master Genies Bestow Luck
  (+3 friendly Luck); Master Genies also gain Turn of Fate (−3 enemy Luck).
  These choices share the stack's three Wishes charges.
- Thane becomes **Sage of the Ages**, starts with Historian, and gains an
  additional +1 Spell Power and +1 Knowledge on each level gained.
- Vidomina unlocks Ghosts as a Wraith upgrade. Soul Harvest temporarily grows
  their stack from the enemy creatures they kill; those gains end with combat.

### Skills, Orders and magic

- Rampart's **Sylvan Tactics** grants +1/+2/+3 Initiative by rank, with perks
  built around waiting, positioning, protection and battlefield opportunities.
- **Perfect Moment** makes a positive creature Lucky Strike deal **3.5× total
  normal physical damage**. It does not grant Luck or guarantee a Lucky Strike.
- Dungeon's faction Skill is now displayed as **Shroud of Nighon**.
- **Focus Magic** moves to Level 1 and replaces Haste in ordinary Sorcery
  availability. **Slow** moves to Level 3 and reduces both Speed and Initiative.
- **Summon Living Armor** is a new Level 1 Sorcery spell: a temporary blue
  armored Skeleton with strong physical protection and increased vulnerability
  to magical damage. Its base duration is three rounds.
- Adds dedicated Feint!, Vanguard! and Summon Living Armor icons.
- **Grave Knowledge** recovers 35% of eligible own Skeleton losses;
  **Bone Collector** raises 25% more Skeletons. The Mana-recovery perk is named
  **Soul Drinker** and restores 1 Mana per newly raised Skeleton, up to 30 Mana
  per battle and the hero's Normal Mana capacity.

### Interface and reporting

- Spellbook entries show names, costs and hero-adjusted effect summaries;
  right-click descriptions provide requirements and formulas.
- Adds dedicated quick-save and quick-load controls and revised specialty,
  spell and Order artwork. Selected new artwork remains provisional.
- In-game bug reporting offers an editable description and optional reviewed,
  sanitized log before opening a GitHub issue draft. Unexpected-exit reports
  use the same review and consent steps. See the
  [bug-reporting guide](players/Bug_Reporting_Guidelines.md).
- Optional main-menu release notifications link to a newer Windows or Linux
  player download. Downloads and installation remain under your control.

### Corrections and compatibility

- Corrects Slow applying twice when Initiative falls back to Speed, and Focus
  Magic parameter-validation warnings.
- Improves Poison and Hex targeting and status handling, Frozen/Cure/Purify
  interactions, and physical-protection handling for mixed damage types.
- Refines combat AI handling of the enabled specialties, Orders, status effects
  and visible battlefield obstacles.
- Existing saves retain their captured rules and values. Start a new scenario
  to use the revised defaults, spell roster and hero profiles.

Thanks to **Matrix4767** for playtesting feedback on Necromancy pacing.

[Download 0.88.1 and read installation instructions](https://github.com/thegandalf196/new-horizons/releases/tag/v0.88.1).
Linux gameplay checks passed for selected scenarios and interface flows. Windows
build and static package checks passed; native Windows startup, gameplay, audio
and save/reload have not been tested for this release. Combat performance remains
a known unresolved issue. Balance and selected artwork remain provisional.

## 0.87.1 Early Access

- Starting Leadership increases by 20% for every hero class; Leadership gained
  per level and ordinary creature Leadership costs remain unchanged.
- Necromancy's perk choices are revised: Death March and Grave Knowledge become
  Basic, Bone and Steel becomes Advanced, and Tomb Guard becomes Expert and
  grants Double Strike.
- Dead Man's Luck replaces Ossuary, granting Skeletons and Skeleton Warriors
  +3 Luck. Boneward grants a 50% chance to resist hostile spells.
- Grave Knowledge recovers 50% of eligible own Skeleton losses. Bone Collector
  raises 50% more Skeletons, while Soul Harvester restores 1 Mana per newly raised
  Skeleton, up to 50 Mana per battle and the hero's Normal Mana capacity.
- Fixes an AI turn failure after a hero exhausts movement during a visit.
- Existing saves retain their captured Leadership values and perk rules. Start
  a new scenario to use this revision.

## 0.87 Early Access

- Feint! and Vanguard! replace Protect! and Flank!: army-wide retaliation
  protection or temporary combat inspiration, without selecting a target.
- The Chosen replaces Crusade! with a level 5 Light spell granting Double Strike,
  unlimited retaliations, Flying and creature Charge to one friendly living,
  non-mechanical stack. Only one stack per army may benefit at a time.
- Necromancy reduces Skeleton Leadership costs. Revised perks develop Skeleton
  protection, retaliation, recovery and Speed rather than alternate raised troops.
- Related perks and hero specialties follow the revised Orders and Light spell.
- Includes targeted combat AI cleanup and a repair for quitting a loaded game.

Download the [Windows or Linux release](https://github.com/thegandalf196/new-horizons/releases/tag/v0.87).
Start a new scenario to use the revised rules; existing saves retain their captured
rules. Detailed effects and formulas are in the
[player wiki](https://github.com/thegandalf196/new-horizons/wiki/Home).

## Historical development baseline — 24 October 2026

This comparison describes the current development version, including changes after
the published Early Access releases. Older saved games may retain earlier rules. New Horizons remains in development;
balance, artwork and some interactions are still being refined.

### Gameplay

- **Hero attributes and creature statistics are separate.** Heroes still develop
  Attack, Defense, Spell Power and Knowledge, but hero Attack and Defense no
  longer automatically add to every creature’s statistics. Their contribution
  comes through Orders and effects that explicitly use them. Base attribute
  growth follows a fixed pattern for each class, giving a Knight and a Wizard
  more distinct development paths.

- **Orders give heroes active military choices.** A hero normally has one Hero
  Action each combat round, spent on either a Spell or an Order. Orders cost no
  Mana. Charge! rewards an advance into melee; Hold the Line! protects troops
  that hold their positions; Focus Fire! directs shooters against a chosen enemy.
  Particular abilities can grant additional, restricted opportunities.

- **Skills now have perks.** Basic, Advanced and Expert ranks remain, but each
  Skill has ten alternative perks. A fully developed Skill has three selected
  perks: one Basic, one Advanced and one Expert. Ordinary advancement alternates
  between a Skill rank and a perk. A level-up can offer up to two Skill choices
  and two perk choices, and you choose one option. When choosing which Skill
  supplies a perk offer, the strongest class weighting is at most twice the
  weakest. Ordinary Skill offers use the full New Horizons class weights.

- **Familiar disciplines have new homes.** Navigation, Pathfinding and Scouting
  become Logistics perks; Scholar and Eagle Eye belong to Learning; Artillery,
  Ballistics and First Aid come together under War Machines. Command develops
  a Might hero’s Orders, Wisdom develops a Magic hero’s spell efficiency, and
  Warcasting rewards alternating between Spells and Orders. Each faction also
  has its own Skill, shared by its two hero classes.

- **Four magic schools become six.** Light, Shadow, Nature, Havoc, Sorcery and
  Chaos replace Air, Earth, Fire and Water as the schools for hero spellcasting.
  Spells and school development have been reorganized, and each town favors a
  pair of schools. All nine towns can build Mage Guilds through Level V,
  including Castle, Stronghold and Fortress.

- **Leadership limits each army slot.** Every creature has a Leadership
  requirement. Divide the hero’s Leadership by that requirement, rounding down,
  to find the maximum number in a stack. All seven slots receive that capacity
  independently: filling one does not consume the allowance in another.
  Leadership grows with the hero and differs by class.

- **Armies use Core, Elite and Champion categories.** These replace the familiar
  seven numbered tiers in New Horizons creature and recruitment displays.
  Categories also matter to abilities that name them; the seven army slots remain.

- **Speed and Initiative have different jobs.** Speed determines combat movement;
  Initiative determines when a stack acts. A hero’s adventure movement is also
  independent of the slowest creature in the army, so bringing slow troops no
  longer reduces the hero’s daily movement for that reason.

- **Academy and Conflux have changed rosters.** Gremlins become Cabirs and Cabir
  Masters, both shooters; Cabir Masters can repair Gargoyles and Golems. Conflux gains
  Wisps and Greater Wisps. The four classical Elemental lines have revised
  statistics and roles. Ice Elementals become melee creatures with a chance to
  Freeze their target. A Frozen stack forfeits its next normal activation unless
  freed beforehand. A physical creature attack Shatters the ice for extra damage,
  freeing the target.

- **Hero identities are being revised.** Starting development, biographies and
  specialties are being reworked. For example, Isra strengthens Necromancy, while
  Malekith strengthens Spellcraft’s contribution to direct spell damage. Rion
  improves Cure and First Aid Tent creature healing; Ayden can recover Normal
  Mana when entering combat with Intelligence active. Nimbus strengthens Learning
  and learns an additional eligible spell with Eagle Eye, while Oris strengthens
  Learning and authorized Mentor teaching. Rion and Verdish start with a First
  Aid Tent when using default equipment; explicitly authored equipment is respected.
  Axsis gains a Mysticism-based refill after victory; Jaegar gains extra day-end
  recovery when Mana is low; Rosic gains a refill on the day's first combat.
  Verdish improves Tent healing and Regeneration's Spell Power component.
  Sanya can teach an additional eligible Scholar spell, while Geon can receive
  one. Tiva gains experience from permanent magical study. Vidomina can turn
  leftover Necromancy value into Zombies after building their dwelling.
  Further individual hero redesigns remain in development.

### Artwork and presentation

- **Tower becomes Academy**, with a desert theme replacing its snowy setting.
  New town and adventure-map artwork, creature backgrounds and related interface
  details support that change.
- **Cabirs, turbaned Magi and Wisps have selected custom battle artwork and
  portraits.** Cabirs and Wisps also have new adventure-map sprites; Cabirs have
  new projectiles.
- **New Mage Guild artwork fills the missing upper levels** in Castle,
  Stronghold and Fortress.
- **The new systems have their own visual vocabulary:** six-school spellbook
  artwork, spell icons and effects, Skill and perk images, Order controls and
  revised hero-development presentation. Selected heroes also have new specialty
  icons; the full hero and specialty-art roster is still being developed.

AI-generated artwork remains **provisional**. Images already included in the game
may still be revised or replaced; their inclusion does not mean the visual work
is finished. Original Heroes III Complete game assets are still required
separately and are not included.

### Still ahead

Further integration, AI and save/load checks, balance work and visual refinement
continue. Governors, regional administration and Caravans are future systems,
rather than features included by this comparison.
