# Performance module checks

Run correctness checks before comparing performance. Record the commit, compiler,
SDK, dependency versions, media backend, build type, workload, warm-up and sample
count. Keep generated logs, result files, game data and build trees outside the
source tree or in ignored directories.

## Core and client suites

Install the dependencies from the repository's platform build instructions and
initialize the submodules. Use the same test data as the CI `test` job, from the
`vcmi-mods/vcmi-test-data` release. A missing resource, script mount or dependency
is an incomplete check, not a passing test or a product regression.

Use separate build directories for each media backend:

```sh
cmake -S . -B ../vcmi-test-sdl2 -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DENABLE_TEST=ON -DENABLE_CLIENT=ON \
  -DENABLE_LAUNCHER=OFF -DENABLE_EDITOR=OFF -DENABLE_MMAI=OFF \
  -DENABLE_VIDEO=OFF -DENABLE_DISCORD=OFF -DENABLE_SDL3=OFF \
  -DENABLE_STRICT_COMPILATION=ON
cmake --build ../vcmi-test-sdl2 --target vcmitest vcmiclienttest
```

Repeat with `../vcmi-test-sdl3` and `-DENABLE_SDL3=ON`. SDL3 needs all four
libraries: SDL3, SDL3_image, SDL3_mixer and SDL3_ttf. Their absence must not silently
turn an intended SDL3 check into SDL2 coverage.

Run from the configured `bin` directory. Check that `config`, `Mods` and `scripts`
resolve to this source checkout; install or mount them if the build configuration
does not copy them. Do not reuse an older installed mod tree for test fixtures.

```sh
cd ../vcmi-test-sdl2/bin
./vcmitest --gtest_output=json:core-results.json
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
  ./vcmiclienttest --gtest_output=json:client-results.json
```

The full core suite covers resource mounts, save metadata, AI admission/recovery,
process observations, sound-independent memory owners and session logs. The
client suite covers redraw composition, upload damage, retained assets, sound
pins, low-memory dispatch and adaptive scene raster. Run both adapters. Preserve
the pre-existing disabled tests in the result summary rather than counting them
as passes. An optional hardware test can be skipped in dummy-driver runs.

For AddressSanitizer, use a separate build with matching resources, compiler and
linker sanitizer flags. Run the full core suite. State whether leak detection was
enabled; an address-error check with `detect_leaks=0` is not a leak check. On a
developer machine, deny writes to the real game-data and log directories for CPU
tests, in addition to the suite's temporary configuration/save roots.

### Native GPU composition

On macOS, explicitly opt in from the SDL3 build's `bin` directory:

```sh
VCMI_TEST_SDL3_METAL_GPU=1 SDL_VIDEODRIVER=cocoa SDL_AUDIODRIVER=dummy \
  ./vcmiclienttest \
  --gtest_filter=ScaledCanvasBlendTest.MetalRenderTargetPreservesLabelsAndClearsScaledTransparentBatches
```

Run with normal user access to Metal, outside a filesystem sandbox. The test
requires Cocoa and an actual Metal renderer and checks pixel readback through
production `Canvas` operations. An unavailable renderer in this explicit run is
a failed or unavailable GPU check, not a software-renderer pass. The test skips
by default in dummy-driver suites. Readback and process startup dominate its
timing; it is a correctness test, not a game-frame benchmark.

## Platform coverage

| Environment | What it establishes | Additional acceptance |
| --- | --- | --- |
| Native macOS core and dummy SDL2/SDL3 | Host owner contracts and software pixel composition | GPU correctness and representative game frame time are separate. |
| Linux container on macOS | Real Linux compiler, libc, filesystem and dummy backend behavior | Record architecture and privileges; it does not cover the CI x86-64 matrix or GPU drivers. |
| Windows cross-compile or Wine | Only the compiled or emulated paths actually exercised | Run native Windows builds and execute the NTFS cases below. |
| iOS SDK cross-compilation | Header, target and availability compatibility of the compiled units | It does not establish successful linking, UIKit visibility, watchdog behavior or physical-device memory limits. |
| iOS Simulator | Startup lifecycle and simulator rendering | It does not establish A7 performance, device memory pressure or old-iOS runtime acceptance. |
| Physical constrained iOS device | Real startup, memory pressure and scene-quality behavior | Repeat on a capable device to check that Auto retains full quality under adequate resources. |

Container tests must run as an unprivileged user on a writable test/build volume.
In particular, root can hide failures in log-directory permission tests. Mount
source read-only and keep temporary results separate from the developer's saves.

### Windows logging

Session-log rotation and retention remain disabled on Windows. Validate guarded
append-only behavior on native NTFS: preserve the previous session bytes, prevent
concurrent writers from sharing one target, refuse reparse-point traversal and keep directory handles
pinned while opening the log. Verify that rejected preparation leaves the file
unchanged. Run the platform-specific `SessionLogArchiveTest` cases and retain the
skip reasons for the POSIX-only archive tests. Wine cannot certify native NTFS
sharing, reparse-point or handle semantics.

The current upstream Windows CI jobs build and package the application; the
`test` job matrix runs on Linux. After configuring the Visual Studio `build`
directory with the matching dependencies from [Building Windows](Building_Windows.md),
enable and run the native tests explicitly:

```bat
cmake -S . -B build -DENABLE_TEST=ON
cmake --build build --config Debug --target vcmitest
cd build\bin\Debug
vcmitest.exe --gtest_filter=SessionLogArchiveTest.* --gtest_output=json:windows-logs.json
```

Use the configuration matching the Conan dependencies; single-configuration
generators put the executable directly in `build\bin`. Run the full core suite
without the filter after the focused check. Record MSVC version, architecture,
filesystem and skip reasons, in addition to compilation success.

### iOS startup and memory

Build the launcher with the supported device toolchain and dependencies, then
follow [iOS startup](IOS_Startup.md). Test successful bootstrap, missing resources,
close during bootstrap and explicit game launch. Check the first visible window
and the absence of a second settings/filesystem initializer. A host Qt syntax
check is useful but cannot replace this run.

Use a deployment target supported by the selected Xcode version. If its project
build rejects an older target, record that toolchain limitation separately from
source availability checks. A successful build with a higher deployment target
does not validate the older OS; keep its compatible-toolchain and device checks
explicit.

For a representative large save, measure launch, hero movement, a battle, one AI
turn, saving and loading that save. Verify scene labels, shadows, alpha ordering,
movement bars and full-quality restoration after motion or pressure. Test Auto,
Full and Economy separately. Inject a low-memory event in a debug run and verify
that only rebuildable owners are reclaimed after their borrowers unwind; saves,
game state, active sounds and pending actions must remain valid. Never infer a
universal process limit from physical RAM or a previous termination threshold.

## Performance comparisons

Compare the same workload and build options against the upstream base. Separate
cold initialization from warm reuse. Keep logs and diagnostic settings equal,
use repeated runs and report both typical time and slow frames. Check game-state
or pixel equivalence independently of the timing probe.

- Resource mounting: count directory constructions while checking last-loader
  priority and distinct mounts.
- Save lists: compare first and repeated opening, mod-context creation and selected
  save validation; do not attribute an upstream metadata index to this series.
- AI: compare cold and warm generations, path order, reserved/retained bytes and
  action equivalence. Admission and reclamation can add cold-path overhead.
- Rendering: measure CPU preparation, upload and actual frame time separately;
  smaller upload rectangles alone are not evidence of faster game frames.
- Memory: sample process footprint, provider freshness, reservations and owner
  retention separately. Unknown headroom stays unknown.
- Battle headcounts: run `--gtest_filter='StackHeadcount/*'` on `vcmitest` and
  retain the JSON timing properties and live-count/action checks at 30, 300 and
  3000 units per stack. This is not a full autobattle benchmark.

The initial Auto thresholds are policy values, not calibration results. Record
each platform/backend's quality transitions and image checks before claiming
automatic tuning or a whole-game speedup. See [rendering quality](Rendering_Quality.md)
and [performance module owners](Performance_Modules.md) for the controls and
fallbacks.
