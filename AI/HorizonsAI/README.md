# HorizonsAI

`HorizonsAI` is a native adventure-map controller. The engine constructs it through the adventure AI factory. It uses VCMI's player callback, ordinary pathfinder, spell mechanics, recruitment rules and server commands. Combat goes through the engine's `CAdventureAI` battle lifecycle and the configured combat controller. There are no learned weights or training data.

## Turn decisions

- At the start of a turn the controller clears the day's movement history and keeps each hero's current objective. A command, its receipt, and any movement or battle it starts finish before the next field decision. Planning resumes from the observed hero position. A rejected or stationary visit exhausts that objective for the day.
- The planner requests paths up to five days ahead. It evaluates visible hostile heroes and towns, mines, artifacts, resources, dwellings, education, reinforcements, and reachable scouting destinations. A frontier tile earns value from hidden sight-boundary samples. The controller follows ordinary walking steps in batches and replans at interactions, layer changes, battles and teleport exits.
- The pathfinder ends a route at a wandering guard or hostile garrison, so the land behind it adds nothing to its value. When no choice scores above zero and no frontier is left, a hero attacks the reachable guard or garrison with the lowest predicted loss, provided the safety ratio is below 0.5. Otherwise a hero walled in by guards would rest every day.
- For each of the eight highest-ranked field choices it estimates the value of one follow-up within three days. It uses shared portions of known land routes to estimate travel and carries the first encounter's predicted losses into the second. This favors an affordable first capture that leaves enough troops to take another. The previous objective earns a small continuity bonus.
- A hero may reverse an edge to retreat or turn around after a visit. Repeating the same directed edge costs movement without opening a new route and is suppressed for the rest of the turn. Each confirmed traversal has a debug trace with the player, day, hero and coordinates. A limit of 256 field and town decisions bounds a turn. The controller reads the server's verdict on every request: a refused query answer is repeated with a safe answer, a refused command is not repeated, and three refused end-of-turn requests in a row stop the controller until an answer is accepted. Before ending the turn it lands a flying or water-walking hero on a tile where the day may end.

## Armies and the map

- Visible wandering guards and mine garrisons expose creature identities and quantity bands. The forecast uses the engine's count estimate for each band. It estimates attrition from relative fighting strength, ranged openings, health, speed, and the attacker's Leadership efficiency. Enemy heroes and towns use the player's authorized army information. Predicted losses use creature AI-value units.
- Defense weighs nearby visible enemy armies against the troops already stationed at each town. The last town and advanced halls have higher value. A hero defending a threatened town can intercept a single beatable invader this turn or hold position. Town Portal can return a distant hero under the actual spell rules. Dimension Door can skip an expensive section of a route using a legal visible landing. Both use engine spell eligibility and movement requirements.
- A weaker courier can meet a stronger friendly hero and deliver troops. Transfer and recruitment consult the active Hard Leadership admission or Command slot planner. Day's March prices the recipient's predicted movement loss, including the movement the courier will spend reaching the meeting. The server applies the transfer. Fresh reinforcements can also come directly from a town's garrison, recruitment stock or visited external dwelling.
- Towns recruit, hire heroes from taverns, and build from the engine's current list of permitted structures. Governors reserve a resident hero, and the administration controller evaluates native project quotes against cost, completion time, expected returns and visible danger. Hero progression answers use the engine's legal offers for skills, perks, Mastery and Command enhancements.

On longer campaigns the first mine of a resource retains its full value. Further sources are discounted when the kingdom already has a stockpile. A courier can reinforce a governor defending a threatened town. In peacetime the controller can move a resident governor into garrison to open the tavern slot, and can mobilize a reserve much stronger than its current field army.

After recruiting, a visiting hero can buy a First Aid Tent or Ammo Cart from the town's actual inventory. The planner checks free equipment slots, gold, the hero's purchase discounts and the troops that would benefit. A Castle Wagon or Stronghold Drum can support a melee army. The heuristic ranks affordable equipment by supported troop value per gold. The purchase goes through the same server request as a player's Blacksmith purchase.

## New Horizons mechanics coverage

| Mechanic | Decision made by this controller |
| --- | --- |
| Orders | The configured battle controller selects Orders during combat. Adventure guard estimates use army profiles. |
| Leadership | Army valuation includes the stack's current efficiency. Recruitment and transfers use Hard Leadership admission or Command placement when active. Command enhancement choices weigh contributions to the eligible slots in the actual army. |
| Spells | Town Portal and Dimension Door use the active adventure spell effect, legal target and current budget. The combat controller owns battle casting. |
| Skills, perks and specialties | Level-up offers compete on army value share invested in shooters, hero class and spellbook, travel, governor residency, and the hero's actual skill-specialty bonus. Examples include a ranged army favoring Archery and Skirmisher, and a resident steward favoring Estates and Architect. Tier completion and offer legality still apply. |
| Governors and plans | Spare residents can be appointed while the strongest field hero stays available. A governor can use the garrison slot to let another hero join at the tavern. If the field commander dies or the reserve becomes substantially stronger, the strongest resident can mobilize. Projects use the current town, project quote, target, resources and time to completion. |
| Day's March | A courier compares troop value with the receiving hero's movement loss. The effective remaining movement after a delivery uses the engine's per-stack projection. The planner also reads current movement after each walk, including any movement the engine awards for Forced March. |

## Scope of the estimates

Guard forecasts approximate combat. Terrain, every spell, tactical Orders and specialty interactions can change the result of the actual battle. The defense radius approximates one visible enemy march and can overstate threats across obstacles. Scouting samples eight directions and can miss a narrow pocket of fog. The second-leg estimate is local to known land routes and does not optimize arbitrary multi-hero logistics. The eponymous game options keep their engine-defined rules and remain authoritative.

The field planner focuses on ordinary capture-and-defeat games. Scripted quest chains, scenario-specific victory conditions, advanced markets, shipyard construction, and a general-purpose adventure spell search are additional coverage areas. Benchmark conclusions require the maps, seeds, difficulty, controller builds and measured outcomes used in the comparison.
