# New Horizons

New Horizons is a single-player reworking of Heroes III built on the open-source [VCMI engine](https://github.com/vcmi/vcmi). It changes how heroes develop, how battles are fought and how towns grow, and it adds new creatures, spells and artwork. It runs on Windows and Linux and needs your own copy of **Heroes III Complete**: the original game files are not included.

[Download the latest release](https://github.com/thegandalf196/new-horizons/releases/latest) · [Player wiki](https://github.com/thegandalf196/new-horizons/wiki) · [Changelog](docs/NEW_HORIZONS_CHANGELOG.md) · [History and philosophy](docs/HISTORY_AND_PHILOSOPHY.md) · [Discord](https://discord.gg/SqYw5DEvsf)

![A battle in New Horizons. The turn queue runs along the top with one portrait per stack in the order they will act. Dashed red outlines mark the hexes beside the enemy stacks, where leaving draws an attack of opportunity.](docs/images/readme/battle-turn-queue-opportunity-outlines.jpg)

## What New Horizons changes

This page describes the current Stable release. The [wiki](https://github.com/thegandalf196/new-horizons/wiki) has the full rules, tables and formulas. Numerical balance and some of the new artwork are still provisional.

### Heroes

- **Skills and perks.** Every Skill keeps its Basic, Advanced and Expert ranks and adds ten perks: four Basic, four Advanced and two Expert. A hero takes one perk from each tier, so two heroes with the same Skill can play differently. Each level-up offers up to four choices, and you take one Skill rank or one perk. See [Skills and perks](https://github.com/thegandalf196/new-horizons/wiki/Skills) and [Hero progression](https://github.com/thegandalf196/new-horizons/wiki/Progression#skills-and-perk-tiers).
- **A Skill for every faction.** Each town has its own Skill, shared by both of its hero classes: Consecrated Arms, Sylvan Tactics, Metamagic, Shroud of Nighon, Demonic Gating, Necromancy, Bloodrage, Handling of Hazardous Beasts and Elemental Tides. See [Faction Skills](https://github.com/thegandalf196/new-horizons/wiki/Skills-Faction).
- **Classes and attributes.** Each of the 18 classes grows its attributes at a fixed rate per level, so a Knight and a Wizard develop in visibly different directions. Each point of a hero's Attack and Defense adds one to every creature in the army, and makes the hero's Orders stronger. See [Classes](https://github.com/thegandalf196/new-horizons/wiki/Classes).
- **Specialties.** The hero specialties of all nine factions have been revised. See [Heroes and specialties](https://github.com/thegandalf196/new-horizons/wiki/Heroes).
- **Hero exchange.** When two heroes meet, the exchange window shows both in full, as the hero window does, and a column between them swaps or moves troops and artifacts in one click.
- **Leadership.** All seven army slots are open to any creature. A hero's Leadership sets how large each stack can be: with the default Hard rule a stack holds at most as many creatures as the hero's Leadership allows for that creature, and every one of them fights at full strength. A new game can also use Soft Leadership, where a stack may grow past that limit and the creatures beyond it keep their full health but add less and less damage, or Off, where stack size is never limited. See [Leadership](https://github.com/thegandalf196/new-horizons/wiki/Progression#leadership-and-unrestricted-army-slots).

![The hero exchange window with two Fortress heroes side by side. Each side shows attributes with their growth per level, specialty, experience, Leadership, Mana, Movement and Vision, Skills with learned perks, equipment and army. A middle column swaps or moves troops and artifacts.](docs/images/readme/hero-exchange-window.jpg)

![The perk window of the Fortress Skill Handling of Hazardous Beasts. Three columns describe what the Basic, Advanced and Expert rank teach the Fortress creatures, with four Basic perks, four Advanced perks and two Expert perks below them.](docs/images/readme/perk-window-hazardous-beasts.jpg)

### Combat

- **Orders: stances and Commands.** A hero has one Hero Action each round and spends it on a spell, a stance or a Command. Orders cost no Mana, and their strength comes from the hero's Attack and Defense. A stance changes how the whole army fights, for a price, until the hero chooses another: Hold the Line, Press the Attack, Spread Out or Volley. A Command is for one stack and one round: Second Wind, Focus Fire, Feint or Stand Ready. See [Orders](https://github.com/thegandalf196/new-horizons/wiki/Orders).
- **Initiative, activation and Holding.** Initiative sets the order in which stacks act, separately from Speed, which sets how far they move. A stack may move and then take one closing action. A stack that Defends without moving is Holding, which switches on hold-your-ground Skills, perks and specialties. See [Combat rules](https://github.com/thegandalf196/new-horizons/wiki/Combat#activation-and-holding).
- **Range.** Every shooter has a Range in hexes. Shots deal full damage up to half of it and half damage beyond, and nothing past it can be shot. Coloured marks on the battlefield show where the active shooter can fire at full or reduced strength. See [Range and shooting](https://github.com/thegandalf196/new-horizons/wiki/Combat#range-and-shooting).
- **Attacks of opportunity.** A unit that leaves a hex next to an enemy takes a free melee strike from it. Dashed red outlines show those hexes, and some creatures and perks are exempt. See [Attacks of opportunity](https://github.com/thegandalf196/new-horizons/wiki/Combat#attacks-of-opportunity).
- **Melee Attack, Ranged Attack and Resistances.** Every creature has a Melee Attack and a Ranged Attack, and shooters no longer lose half their damage in melee. Melee, Ranged and Magic Resistance each reduce damage of their kind by a percentage, up to 50%. No spell is rejected outright: Magic Resistance reduces spell damage and weakens or shortens hostile effects. See [Resistances](https://github.com/thegandalf196/new-horizons/wiki/Combat#resistances-and-damage-reduction).
- **War machines and supply.** War Machines governs the Ballista, the Catapult and town towers. The new Quartermaster Skill governs the Ammo Cart and the First Aid Tent, and each faction's Blacksmith sells its own version of both, with its own effect. Cure, Life Drain and the First Aid Tent can bring fallen creatures back to a surviving stack. See [Field healing and faction equipment](https://github.com/thegandalf196/new-horizons/wiki/Combat#field-healing-and-faction-equipment) and [Quartermaster](https://github.com/thegandalf196/new-horizons/wiki/Skills-Martial#quartermaster).
- **Forecasts.** Hovering an attack or aiming a damaging spell shows the expected casualties on the battlefield.

![The Orders window during a battle. Four stances and four Commands show their current strength for this hero, for example Hold the Line with physical damage taken -15%. The stance in force has a bright frame.](docs/images/readme/battle-orders-window.jpg)

![The creature window of a Gnolls stack. It lists Melee Attack, Defense, Range, Damage, Health, Speed, Initiative, three Resistances, Leadership Cost and Rank, a panel of four Elemental Resistances, and the ability card Cannibalism.](docs/images/readme/creature-card-gnolls-cannibalism.png)

### Magic

- **Six schools.** Light, Shadow, Nature, Havoc, Sorcery and Chaos replace the four elemental schools for hero magic, each with its own Skill and perks. Every town can build all five Mage Guild levels and favors two of the schools. See [Magic and spells](https://github.com/thegandalf196/new-horizons/wiki/Spells) and [Mage Guilds](https://github.com/thegandalf196/new-horizons/wiki/Towns#mage-guilds-and-preferred-schools).
- **Adventure spells** such as Town Portal, Fly and Dimension Door are bought for a town once its Mage Guild is high enough, and share one cast per day. See [Adventure Magic](https://github.com/thegandalf196/new-horizons/wiki/Adventure-Magic).

### Creatures

- **Academy** is the desert-themed faction. Its Gremlins become Cabirs, which shoot in both forms, and Master Genies bless allies or curse enemies with three wishes per battle.
- **Rampart's** Pegasi become Priestesses and Archpriestesses: flyers with a short-range Magic Shot.
- **Conflux** gains Wisps and Greater Wisps, and the Faerie as a second upgrade of the Sprite. The four Elemental lines become Elite creatures.
- **Fortress** creatures learn abilities of their own from the faction Skill: Gnolls can devour a corpse within reach to heal and bring back their fallen, and Hydras regenerate with Immortal Flesh.
- Monks, Magi, Liches and their upgrades fire a Magic Shot that only Magic Resistance reduces.

See [Creature abilities and changes](https://github.com/thegandalf196/new-horizons/wiki/Creatures) and the [creature roster](https://github.com/thegandalf196/new-horizons/wiki/Creature-Roster).

### Towns and the adventure map

- **Town development.** Towns have a Town Level and a specialization that comes with the town's name. A hero appointed governor earns experience for administering the town and can commission projects in six fields: Terrain, Economic, Military, Magic, Logistics and Faction. See [Governors and regional projects](https://github.com/thegandalf196/new-horizons/wiki/Towns#governors-and-regional-projects).
- **Caravans** move recruited creatures and garrisons between friendly towns.
- **Day's March.** Troops keep the share of the day's march they have left when they pass from hero to hero, so relaying an army through several heroes no longer carries it further in one day. See [Day's March](https://github.com/thegandalf196/new-horizons/wiki/Progression#days-march).
- **Your choice per match.** The Options window of a new game sets the Leadership rule, neutral army size and recruitment growth, and turns Town Development, March, Caravans and Fog of War on or off. A Restore defaults button sets every option back to the game's default.

![An Academy town in its desert setting. The bar under the town view shows the town's name with its Town Level, the governor's crown on the town portrait and the Caravans button at the right.](docs/images/readme/town-screen-academy-town-level.jpg)

![The Town Governor window with the Governor Projects picker open. The governor chooses a field of work: Terrain, Economic, Military, Magic, Logistics or Faction.](docs/images/readme/town-governor-projects.jpg)

![The NH Options tab of the New Game screen, with the Leadership slider on Hard, sliders for neutral army size and recruitment growth, checkboxes for Town Development, March and Caravans, and the Restore defaults button.](docs/images/readme/new-game-nh-options.png)

### Computer players and the launcher

- **One AI for every computer side.** The New Horizons AI plays enemy and allied heroes, neutral armies, Quick Combat and auto-fight, and it uses Orders, spells, town development and the faction war machines. In battle it weighs every attack of opportunity a move would draw before it commits to the path. Some battles and computer turns are still slow.
- **Stable and Beta tracks.** The launcher opens on the release artwork, installs and updates the game, links to the Discord server and lets you choose a version track. Beta installs beside Stable and keeps its own saves and settings.

## Download and install

1. Download the package for your system from the [latest release](https://github.com/thegandalf196/new-horizons/releases/latest): the **Windows x64 ZIP** (Windows 10 and 11) or the **Linux x64 tar.gz** (built for Ubuntu 26.04; other distributions are not verified).
2. Extract the whole package into a new folder of its own.
3. Start the launcher (`new-horizons.exe` on Windows, `new-horizons-setup` on Linux), press **Play** and select your Heroes III Complete folder, the one that contains `Data`, `Maps` and `Mp3`. The original installation is read and not changed.

The [Windows installation guide](docs/players/Installation_Windows.md) has the details, and the Linux package includes its own `README-New-Horizons.txt`.

**Stable** is the ordinary release and the one the wiki describes.
**Beta** offers the prereleases that lead up to the next Stable version; choose it in the launcher's Version track if you want to try changes early.

Saves from much older versions may not load after an update; the wiki lists the current [save compatibility](https://github.com/thegandalf196/new-horizons/wiki/Home#save-compatibility). To report a problem, read the [bug-reporting guide](docs/players/Bug_Reporting_Guidelines.md).

## Learn more

- The [player wiki](https://github.com/thegandalf196/new-horizons/wiki) documents the Skills and perks, the combat rules, Orders, spells, creatures, heroes and towns.
- The [changelog](docs/NEW_HORIZONS_CHANGELOG.md) records what each version changed.
- The [Discord server](https://discord.gg/SqYw5DEvsf) is the place for questions, feedback and bug reports.
- [History and philosophy](docs/HISTORY_AND_PHILOSOPHY.md) is the author's account of why he changed a game he loves, what he wanted heroes, armies and towns to become, and how AI tools were used to build this project.

## Credits and thanks

New Horizons exists because the [VCMI](https://github.com/vcmi/vcmi) contributors rebuilt the Heroes III engine as an open-source project. The author's thanks to them and to the others who shaped this project are in [History and philosophy](docs/HISTORY_AND_PHILOSOPHY.md#a-debt-of-gratitude). Much of the new artwork was made with generative AI and is provisional; artists who would like to contribute are welcome, as that page explains.

## License and source

New Horizons is developed by gandalf196 on the [VCMI engine](https://github.com/vcmi/vcmi). Engine licensing is retained in [license.txt](license.txt), with contributor credits in [AUTHORS.h](AUTHORS.h). Upstream technical documentation remains in [docs/Readme.md](docs/Readme.md).

Selected artwork delivery and provenance are recorded in [NHART_DELIVERY.md](docs/NHART_DELIVERY.md). Original Heroes III Complete game assets are required separately and are not included.
