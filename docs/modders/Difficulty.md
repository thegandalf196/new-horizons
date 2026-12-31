# Difficulty

The new-game screen has three independent choices.

- **Computer's Play**, the chess piece, says how well the computer plays. The AI reads it with
  `cb->getStartInfo()->getComputerPlay()`, and [config/ai/horizons/play.json](../../config/ai/horizons/play.json)
  says what each piece does. Map objects, timed
  events, quests, rewards and map scripts that are limited to certain difficulties follow the piece too.
- **Your Starting Resources** is the step for human players.
- **Computer's Starting Resources** is the step for every computer player.

The steps are Lavish, Ample, Fair, Meagre and None. Each has one row under `startingResources`, and gives the
same amounts to a human and to a computer player. The rows under `human` and `ai` hold bonuses for the players
on that step. They keep the names of the chess pieces: `pawn` is Lavish, `knight` Ample, `rook` Fair, `queen`
Meagre and `king` None. `resources` in those rows is no longer read.

No choice changes the income of computer players. They always use the row `knight` of the
`resources.weeklyBonusesAI` game setting, which is empty; a seat's handicap can change its income.

A campaign scenario has one level, which stands for the piece and the human step. Its computer players
start with Meagre.

Difficulty configuration is located in [config/difficulty.json](../../config/difficulty.json) file and can be overridden by mods.

## Format summary

```json
{
	"startingResources": //what a player starts with, human or computer
	{
		"lavish": { "wood" : 30, "mercury": 15, "ore": 30, "sulfur": 15, "crystal": 15, "gems": 15, "gold": 30000 },
		"ample": {},
		"fair": {},
		"meagre": {},
		"none": {}
	},
	"human": //parameters impacting human players only
	{
		"pawn": //parameters for one step of the starting resources
		{
			//bonuses will be given to player globally
			"globalBonuses": [],
			//bonuses will be given to player every battle
			"battleBonuses": []
		},
		"knight": {},
		"rook": {},
		"queen": {},
		"king": {}
	},
	"ai": {} //the same rows, impacting AI players only
}
```

## Bonuses

It's possible to specify bonuses of two types: `globalBonuses` and `battleBonuses`.

Both are arrays containing any amount of bonuses, each can be described as usual bonus. See details in [bonus documentation](Bonus_Format.md).

`globalBonuses` are given to player on the beginning and depending on bonus configuration, it can behave diffierently.

`battleBonuses` are given to player during the battles, but *only for battles with neutral forces*. So it won't be provided to player for PvP battles and battles versus AI heroes/castles/garrisons. To avoid cumulative effects or unexpected behavior it's recommended to specify bonus `duration` as `ONE_BATTLE`.

For both types of bonuses, `source` should be specified as `OTHER`.

## Example

```json
{ //will give 150% extra health to all players' creatures if specified in "battleBonuses" array
	"type" : "STACK_HEALTH",
	"val" : 150,
	"valueType" : "PERCENT_TO_ALL",
	"duration" : "ONE_BATTLE",
	"sourceType" : "OTHER"
},
```

## Compatibility

Starting from VCMI 1.4 `startres.json` is not available anymore and will be ignored if present in any mod.
Thus, `Resourceful AI`  mod of version 1.2 won't work anymore.
