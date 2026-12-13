# Running tests

Build with `cmake --build --preset debug`; Debug keeps undefined-behaviour traps
and checked standard containers enabled. Run `ctest --preset debug-fast` during
iteration and `ctest --preset debug-full` before handing off generation or gameplay
changes. The `debug` test preset also selects full checks. Equivalent Release
presets are available. Fast aims for 30 seconds; measure on the target machine.

Fast checks include pure logic and explicit geometry fixtures, representative
crop rows, terrain/LOD math, bounded streaming coverage and upload policy, and
seeded gameplay invariants. Full adds reconstruction and broad regional capacity,
land-cover, mesh, vegetation and threaded generation sweeps. Case-level doctest
`full` suites distinguish expensive cases within mixed source files; CTest labels
select complete fast/full runs. Nothing is hidden from the full selection.

Four CTest groups share process-local plans for core planning, geometry, gameplay,
and regional streaming; cheap independent suites retain individual test names.
`TOWN_TEST_METRICS=1` prints plan construction time by seed and region. Fixtures
share const plans only; mutable physics and streaming worlds remain per test.
For targeted checks use `town_tests --source-file=*/tests/test_crops.cpp` or a
case filter. `--duration --reporters=xml --out=results.xml` records case costs and
assertion counts. Keep timing logs and captures in ignored scratch space.

Run `ctest --preset release-benchmark` separately without competing tests or
builds to measure plan construction. Correctness tests have no plan wall-clock
budget. Measure rendering separately with street benchmarks and flyovers in
Release, including live traffic, pedestrians, detailed buildings and trees.
