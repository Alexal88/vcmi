# Performance modules and validation

The changes are independent owner-level topics rather than a device profile.
They do not require a particular map, mod collection, private graphics bank or
save modification.

The [iPad mini 2 case study](Constrained_Device_Case_Study.md) records the device
goal, tested hypotheses, player acceptance and their relation to this series.

| Topic | Owner / switch | Compatibility and fallback |
| --- | --- | --- |
| Resource-directory deduplication | Filesystem mount construction | Preserve last-loader priority and distinct mounts/symlink spellings. |
| Save-list checks | ScenarioListBuilder request snapshot | Current lightweight metadata remains authoritative; actual loading rechecks current mods. |
| Callback redraws | WindowHandler batch | Coalesce resource/garrison painting; full composition for unknown widget opacity/bounds. |
| Screen transfer | Software Canvas damage / SDL adapters | Complete upload for unknown writes, filters, replacement or failed upload. |
| Graphical asset lifetime | Map renderer and existing asset-cache size | Preserve visible, async and external pins; reclaim rebuildable idle owners. |
| Memory observations | Process-local MemoryBudget | Unknown stays unknown; tickets are admission evidence, not an OS allocation guarantee. |
| AI path storage | Nullkiller2 generation boundary | Preserve path order and generation validation; reclaim after workers/borrowers unwind. |
| AI allocation recovery | AIGateway | One retry before commands; never replay committed commands or claim an unaccepted EndTurn succeeded. |
| Sound retention | Existing sound owner | Active, paused and looping channels pin buffers; mixer callbacks never free cache data. |
| Adaptive scene raster | `video.renderingQuality` | Auto by default; Full retains quality and cache cleanup; Economy is explicit. |
| iOS bootstrap | Launcher startup owner | First window precedes sole-owner resource initialization; main-thread UI, joined cancellation. |
| Session logs | Existing file-target setup | Preserve prior sessions; bounded POSIX archive retention, guarded append-only on Windows. |

See the corresponding developer documents for owner contracts and focused tests.
See [performance checks](Performance_Testing.md) for reproducible commands,
platform coverage and the measurements required for performance claims.
No new memory number is a universal process limit. Cache retention limits and OS
headroom are different concepts. A pressure response cannot promise that arbitrary
third-party allocations will never be terminated by the operating system.

## Existing upstream behavior retained

Map cache output already uses a few toroidal bands, so no duplicate band-copy
mechanism is added. Current save serialization already has unordered pointer and
string lookup tables and independently compressed metadata/header/state chunks.
The older serializer/index changes must not be transplanted over those owners.
Compression settings, save format and autosave cadence are unchanged.

Precomputed graphics remain a separate research topic: no bank, producer, reader,
LZ4 dependency or private resource format is introduced. Promote such a topic only
after a reproducible speed/memory benefit on a constrained physical device.
The battle headcount benchmark is diagnostic and changes no decision heuristic.

## Check surface

Use the repository dependency setup and configure `ENABLE_TEST=ON`. Core-only
checks need `vcmitest`; configure `ENABLE_CLIENT=ON` to also build
`vcmiclienttest`. Explicitly configure `ENABLE_SDL3=OFF` and `ENABLE_SDL3=ON` in
separate build directories to exercise both adapters. Run binaries from each
configured `bin` directory so the test resource mount is available. Client CPU
checks support `SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy`.

Tests isolate generated configuration, maps and saves in a unique temporary
root. Keep benchmark outputs, logs, maps, reports, screenshots, build trees and
private game data out of source history. A protected real-data write-denial
profile is useful as a second boundary on developer machines.

Run the full core suite, both client suites, iOS launcher build/startup checks,
Windows builds and native Windows tests, and Linux CI before release. The current
Windows CI matrix builds/packages; the CI test matrix is Linux-only. Software renderer-target tests exercise
SDL3 composition but do not prove hardware GPU frame time. Host syntax tests do
not prove UIKit visibility, old-iOS availability or watchdog acceptance. Physical
device acceptance must preserve the user's original saves, settings and mods.

Performance reports must state the exact build and workload, warm-up policy,
repetitions, correctness oracle, CPU/frame time, memory and limitations. Smaller
upload area, fewer retained owners or a passing microbenchmark is not evidence
of a whole-game speedup. Memory admission adds cold-path cost; compare cold and
warm results separately rather than hiding that tradeoff in one average.
