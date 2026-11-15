# Battle decision measurements

`StackHeadcount/BattleEvaluatorCountTest` repeats the production evaluator at
30, 300 and 3000 creatures per stack, keeping stack count, creature types,
positions and simulation depth fixed. Each case records preparation and decision
nanoseconds in GoogleTest XML, checks repeatable action targets, and verifies that
the live battle counts have not changed. The first iteration is warm-up; compare
medians of later iterations across repeated alternating runs, with the same build,
logging level and machine load.

Run `vcmitest --gtest_filter='StackHeadcount/*' --gtest_output=xml:counts.xml`
from its configured `bin` directory. Keep XML outside source history. Changing
headcount can legitimately change a decision; reproducibility is checked within
each case, not between different armies. This small fixture does not represent
all spell-rich or multi-stack battles and must not be called a whole-autobattle
benchmark. Repeat a separate matrix varying stack count, spells and simulation
depth when investigating a real slow battle.

The existing `CBattleAI::activeStack` trace identifies the active stack and
reports spell/evaluation and final decision elapsed times. No decision heuristic,
simulation depth or production logging default is changed by this benchmark.
