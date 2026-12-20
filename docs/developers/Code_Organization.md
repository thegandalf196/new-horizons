# Code Organization

Keep each new file and function focused on one coherent responsibility, with a
clear name and a narrow interface. This is guidance for writing and reviewing
code; no tool enforces a size limit and no size records are kept.

## Where new rules go

Before implementing a feature, find the existing owner of its rules, state,
authoritative execution, presentation and AI valuation. Extend that component,
or add a small separate one, rather than growing a central file.

Do not add to the largest functions, such as the attack resolution and the AI's
attack evaluation, when a rule can be data or a small separate unit. A planned
consolidation will shrink them; new special cases there make that harder.

Shared deterministic rules belong in the shared library layer, so the
simulation, the AI and the interface ask one place. Authoritative RNG and state
changes stay in simulation execution. The interface owns interaction and
presentation; the AI owns candidate policies and utility.

## Changing existing code

Large existing files are debt to reduce when it helps the change at hand, not
a target to split for its own sake. Splitting by size alone adds files and
includes without reducing the number of places a rule lives. Prefer changes
that remove a copy of a rule.

Do not shorten code by compressing statements, deleting explanations or adding
forwarding layers. Keep useful names, comments and explicit execution order.

## Tests

Test behaviour: what the game does, not how its source text reads. Keep
deterministic state and packet comparisons separate from timing observations;
evaluate performance under the
[measurement protocol](../NH_PERFORMANCE_EXPERIMENT.md).
