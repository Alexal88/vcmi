# Case study: comfortable play on iPad mini 2

A VCMI 1.7.5-based build was adapted for an iPad mini 2 running iOS 12.5.8,
with an A7 processor and 1 GiB of RAM. The goal was to continue an existing
Horn of the Abyss campaign with its saves and mod content, including large maps
and battles. Opening the launcher or loading one small map was insufficient.

The device project reached that goal. After repeated physical trials, the
player reported comfortable play and described the result as working very well.
The trials covered map movement, battles, resource and army windows, and saving
and loading. This is player acceptance of the combined device build, without
a claim of constant frame rate or smooth operation on every map.

The proposed upstream series extracts reusable mechanisms from that work onto
the current engine. Its host tests and platform builds are separate evidence
from the older device build's acceptance. The complete upstream series has not
been installed and accepted on this iPad.

## Loading the game exposed several different failures

With HD content and xBRZ 2x scaling, initial save loads exceeded the device's
usable process memory. Jetsam reports showed a 700 MiB process ceiling in the
observed runs. That value was evidence about those terminations, not a portable
budget for VCMI. The game state, source images, scaled variants, presentation
surfaces, sound buffers and AI workspace all competed for memory.

Bounding the derived-image cache helped make loading possible. Repeated image
preparation and visible stalls remained. A larger cap could not
be justified from apparent spare memory alone: owners outside the cache could
keep images alive after eviction, and upcoming allocations still needed
headroom. Removing portraits did not make the desired HD configuration
reliably fit. A lighter profile
loaded successfully but left pixel edges the player found unacceptable.

The resulting direction was explicit ownership and reclamation of rebuildable
resources. The upstream series shares bounded retention across SDL backends,
releases offscreen map owners, accounts for pending images, and preserves active
or externally held resources. Process observations and scoped allocation
reservations remain distinct from cache capacity. Unknown OS headroom remains
unknown; no universal 700 MiB limit is introduced.

A later startup crash had a different cause. Two scene-creation watchdog reports
allowed approximately 19 seconds while the main thread traversed mod directories.
Symbolication reached filesystem loading, before the graphics bank decoder.
Repeated directory-provider scans each took about 5.4 seconds. Identical provider
paths were deduplicated while preserving last-provider precedence and distinct
mounts. The upstream filesystem change retains that ordering contract.

The iOS bootstrap change also presents the first window before exclusive non-UI
resource initialization. This addresses responsiveness and watchdog exposure;
background initialization alone does not eliminate the cost of scanning files.

## Save selection needed metadata reuse

Hundreds of saves made the selection window slow and increased memory during
browsing. A recorded cold scan of 372 entries took about 14.9 seconds. A later
recorded repeat scan was below one second. These are different observations,
not a controlled speed ratio.

The device branch introduced an index so repeat browsing could reuse metadata
instead of repeatedly inspecting the saved game. Actual loading still required
fresh compatibility checks. During upstream preparation, the current save-file
and lobby code already provided lightweight metadata handling. The proposed
change therefore reuses one mod-verification snapshot per list request instead
of introducing the old persistent index or bypassing selected-save validation.

## Movement stutter was not simply slow animation

Changing the hero's configured movement time from 150 ms to 50 ms did not remove
the perceived pauses. The view advanced in jumps: the animation delay and the
work needed to prepare and present a frame were different costs.

Selecting OpenGL ES 2 on the actual device produced a substantial improvement;
the player accepted opponent turns but still found hero movement too slow.
The passes used different game states, so no controlled total-turn speed ratio
is assigned to that setting. This remains a device configuration result. The
proposed series supports both SDL adapters without forcing one renderer on all
devices.

Deferring minimap updates was also tested. The gate executed, but the player
reported no useful improvement and the trial was rolled back. The remaining
stalls could not be explained by the minimap rectangle alone. Cache observations
in that trial also did not justify increasing the cache cap blindly.

The useful changes targeted repeated image lookup and preparation, retained
map-image owners, copying cached map output, and transferring changed screen
regions. The current series adds shared asset-lifetime handling and software
Canvas damage tracking with full-upload fallback. Current upstream already
copies cached map output in a few toroidal bands, so that older optimization
is not duplicated.

The player permitted reduced scene detail during motion and found the first
such trials much better, with the loss of sharpness barely noticeable during
movement. The local mode was triggered by motion. For upstream, this became
an explicit rendering policy: Auto responds to sustained measured pressure,
Full keeps full scene quality, and Economy is manual. Text and interface layers
remain full resolution, with recovery hysteresis for scene quality.

This is a deliberate visual tradeoff. The old motion-triggered profile is not
presented as a pressure-calibrated implementation of the new Auto policy.

## Shadows and large jumps required correct resource lifetimes

Switching to distant heroes initially caused crashes. Scrolling and animation
also exposed gray shadow regions and repeated visual preparation. These symptoms
required checks of image ownership, fallback variants, alpha composition and
cache invalidation, rather than treating every visible defect as an allocation
failure.

The upstream asset changes retain visible, pending and externally pinned images
while making offscreen owners reclaimable. Damage tracking falls back to a
complete update for unknown writes, target replacement and failed uploads.
Scaled transparent batches preserve their source alpha. Software pixel tests
and an opt-in Cocoa/Metal test cover labels, translucent layers, repeated scale
changes and stale-pixel clearing. Those tests establish their pixel contracts;
they do not attribute every historical shadow artifact to one defect or measure
device frame time.

## Pauses before objects included autosaving

Some pauses immediately before visiting an object looked like missing object
graphics or a need to preload the whole route. The device logs instead showed
before-visit autosaves taking hundreds of milliseconds, including observations
around 272 to 547 ms. Predictive graphics loading would not remove that work.

The device branch reduced serializer lookup and buffer-growth costs while
retaining autosave cadence and checking save compatibility. Save/load round
trips were part of physical testing. Current upstream already has unordered
identity lookup and separately compressed save chunks. The proposed series
keeps that implementation, save format and autosave cadence; the older serializer
patch is not transplanted over it. Further compression changes require a current
workload measurement.

## Long sessions exposed memory outside the image cache

After initially successful play, some turns accumulated enough work or retained
state to cause allocation failures. A warning without usable recovery left the
player stuck. Automatically reloading the same save could repeat the failed
turn and enter a loop. These were failures of admission, ownership and recovery
coordination, not evidence that another fixed cache cap would solve all cases.

The device work introduced coordinated reclamation and safer AI workspace
lifetimes. In the current engine, path storage already has a generation-based
pool, so the series adapts admission and reclamation at that boundary. Workers
and borrowers must unwind before storage can be released. Decoded sound buffers
also receive explicit retention and reclamation; active, paused and looping
channels remain pinned. Audio is not claimed to be the sole cause of a historical
memory termination.

Historical source inspection found duplicate sound decoding and retention of
an unused decoded copy. Repeated zero-byte cleanup attempts were another cost.
The proposed reclaimer avoids repeating an empty attempt until its owner
generation or pressure warning changes; a reported release still needs a fresh
admission check.

Recovery is bounded. One retry is allowed only before AI commands are committed;
already executed commands are never replayed. Pending queries and completion
remain part of the cancellation contract. The upstream proposal does not import
the device branch's automatic save-reload protocol.

Memory admission has a cost. Host pool benchmarks show slower cold allocation
than the upstream baseline in the measured cases. Warm reuse and memory-release
behavior must be assessed separately; this is not a claim that the whole AI turn
became faster.

## Markets, garrisons and battles needed the right attribution

Resource exchange, recruitment, army merging and large battles caused long
apparent freezes. In one retained diagnostic session, a market frame took about
6.6 seconds, including about 5.9 seconds of redraw and only about 14.5 ms of
upload. Selected server operations were commonly in the millisecond range.
The client could spend far longer repainting or preparing resources after an
otherwise short state update.

The device correction coalesced visual notifications while keeping model
updates immediate. The upstream WindowHandler owns weak pending repaint
requests, batches callbacks, preserves requests raised during painting, and
uses full composition when opacity or restoration bounds are unknown. This
also avoids drawing translucent overlays twice. Deferring a full repaint must
not suppress useful progress indicators such as the hero's movement-points bar.

The hypothesis that battle cost scaled with each creature inside a stack was
tested at 30, 300 and 3000 creatures per stack. The controlled fixture did not
show proportional growth. That does not exclude count-dependent work elsewhere,
complete autobattle costs, spells or rendering. The proposed series includes a
diagnostic headcount benchmark, without claiming a new battle heuristic or a
general constant-time battle algorithm.

The device branch also addressed safe load/menu transitions during active work.
Its full session-retirement implementation is not transplanted into a different
upstream lifecycle. The current proposal retains the narrower AI cancellation
and allocation-recovery contracts; the older lifecycle work remains a separate
integration topic.

## Precomputed graphics were an experiment, not a required dependency

xBRZ 2x frames were prepared on the Mac, including graphics beyond the initial
test map, and checked against ordinary scaling. Thousands of compared images
had matching pixels. The work explored packed storage, fast decoding and reuse
to avoid repeating scaling on the iPad.

Pixel equivalence did not establish a speed or memory benefit. The bank added
storage, indexing, loading and decode costs. Small controlled Mac probes were
slower with bank lookup than recomputation, and the player later found the game
comfortable with the bank disabled. That trial was not a controlled ON/OFF pair.
The separate contribution of the bank was therefore unproven.

The bank was removed from the iPad and retained on the Mac for further research.
No graphics bank, producer, private resource format or LZ4 dependency is included
in this series. Existing full-quality content can use the ordinary resource path.

## Retained evidence and upstream scope

Detailed logs were kept because the player could identify stalls during real
play. A later retained session contained 123 saves over approximately 48 minutes,
but an overwritten earlier part of a session prevented correlation with every
screenshot. Reducing log detail was not accepted as the performance solution.
The upstream logging change preserves prior sessions with safe file ownership
and bounded archive retention; Windows uses guarded append-only targets.

| Device finding | Proposed owner or disposition |
| --- | --- |
| Duplicate startup traversal and first-window blocking | Filesystem deduplication; owned iOS bootstrap worker. |
| Expensive repeat save browsing | One mod-verification context per list request; current lightweight metadata retained. |
| Repeated callback paints | WindowHandler batching with composition fallback. |
| Large transfers and transparent layers | Canvas damage tracking and scaled-alpha composition in SDL2/SDL3. |
| Image residency and offscreen owners | Bounded asset retention, pending-image accounting and safe owner pruning. |
| Aggregate memory and AI allocation failure | Process observations, reservation tickets, owner reclamation, generation-safe AI storage and bounded recovery. |
| Retained decoded sounds | Sound-owner cache with playback pins. |
| Scene cost on constrained hardware | Auto/Full/Economy policy; full-resolution UI and explicit recovery. |
| Creature-count hypothesis | Diagnostic benchmark; no battle-heuristic rewrite. |
| Lost session history | Safe session-log preservation. |
| Renderer selection and minimap trial | Device configuration evidence and a rejected hypothesis; no forced global setting. |
| Toroidal map copies and serializer lookup | Already present in current upstream; retained. |
| Precomputed graphics and full automatic reload | Separate research or lifecycle work; not included. |

The accepted device build demonstrates that the practical goal was achievable.
Each upstream mechanism still has its own correctness and performance boundary.
See [performance modules](Performance_Modules.md) and
[performance checks](Performance_Testing.md) for those contracts and validation.
