# VCMI on iPad mini 2 · Patch guide

**Patch series and device testing** · [Aleksei (@Alexal88)](https://github.com/Alexal88)

**Feedback** · [alexal1988@gmail.com](mailto:alexal1988@gmail.com)

A 1 GiB iPad mini 2 running iOS 12.5.8 ran out of process memory loading a 180 × 180 two-level HotA campaign map. The original device investigation covered loading, adventure map movement, AI turns, combat and saving. This fork separates the changes for review and reuse. An AI coding agent assisted with implementation.

**[Browse the 34 VCMI commits](https://github.com/Alexal88/vcmi/commits/mini2/series) · [Combined source](https://github.com/Alexal88/vcmi/tree/9face486248b08156f06fcf8fe66daf172985231) · [SDL_ttf change](https://github.com/Alexal88/SDL_ttf/commit/acb409fedff74c78abe453faa1b02133d6e191d5) · [Device field notes](https://github.com/Alexal88/vcmi/blob/9405b4e77429a02407f4fb55b272a858de150d70/docs/developers/iOS_Mini_2_Field_Test.md)**

## Attribution and licensing

The original text of this guide is licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). When sharing it or an adaptation, credit **Aleksei (@Alexal88)**, link to [this guide](https://github.com/Alexal88/vcmi/blob/mini2/index/MINI2_PATCHES.md) and the license, and indicate any changes.

The VCMI patches retain the project's [GNU GPL v2 or later](license.txt) terms. The [SDL_ttf code](https://github.com/Alexal88/SDL_ttf/blob/86e8177136780a014fc66f2d9dc5553fb00f4284/LICENSE.txt) retains its zlib license. If you port or squash a patch, please credit **Aleksei (@Alexal88)** and link to the original commit. This request adds no license condition to the code.

## How to use this guide

- **Review one change.** Its title opens the single commit on a topic branch. The branch includes the prerequisites listed for that change, including their transitive dependencies. A dash means the branch starts directly at [VCMI develop @ 1ae94019a](https://github.com/vcmi/vcmi/commit/1ae94019ac792311118c85a0d828a7c56fc08f18).
- **Take the complete set.** Use `mini2/series`. It contains 34 commits in application order. The **series** links show each change against its immediate predecessor. The topic and series commits have matching added and removed lines, with different surrounding context where needed. Combining topic branches manually can cause conflicts in shared files.
- **Numbering.** The original labels are stable. The save writer and its caller became 16a and 16b. Item 03 lives in SDL_ttf. That gives 35 changes across two repositories. The shared reclamation interface in 28 precedes its consumers in 24–27.
- **Integration.** Review 24–27 together when testing image allocation failures and quality recovery. For older iOS devices, follow the [device calibration guide](https://github.com/Alexal88/vcmi/blob/9face486248b08156f06fcf8fe66daf172985231/docs/developers/Process_Memory_Admission.md). Keep calibration local to the device.

To export a sequential patch set from a local VCMI checkout, fetch the combined branch and verify its tip before exporting.

~~~sh
git fetch https://github.com/Alexal88/vcmi.git refs/heads/mini2/series
test "$(git rev-parse FETCH_HEAD)" = "9face486248b08156f06fcf8fe66daf172985231" &&
  git format-patch -o mini2-patches 1ae94019ac792311118c85a0d828a7c56fc08f18..FETCH_HEAD
~~~

## Verification and limits

- Each VCMI patch applied cleanly to its declared parent. All 34 exported patches also applied in sequence to the pinned base, reproducing the expected tree at every step. The final source spans 120 files with 4,981 additions and 811 deletions. Profiling logs and the external SDL_ttf patch are outside the series.
- For both the topic branches and the combined sequence, Clang checked changed C++ translation units without precompiled headers using the available iOS and macOS build configurations. The SDL2 adapter was checked separately. For build-only item 04, CMake generated the unsigned arm64 iOS Ninja target in isolation.
- The combined sources matched the macOS and unsigned arm64 iOS client builds, with the external font fix linked separately. On macOS, 44 focused engine tests passed. External fixtures passed nine SDL3 checks and a memory test suite under ASan and UBSan. The focused run excluded an unrelated Boost path compilation failure in `DataMigrationTest.cpp:102`.
- A software-rendered Mac replay exercised object fades, the town and building screens, and return to the map. The input save checksum was unchanged both normally and with 40 MiB of simulated headroom.
- The [device observations](https://github.com/Alexal88/vcmi/blob/9405b4e77429a02407f4fb55b272a858de150d70/docs/developers/iOS_Mini_2_Field_Test.md) come from an earlier instrumented build. This split series has no new device replay or per-patch performance measurements. An observed shutdown during a manual save remains unverified.

## Fonts and battle queue

### 01 · [Share font source bytes across sizes](https://github.com/Alexal88/vcmi/commit/2406b66f953ddbef4cabf1ec8623523b9d75f615)

Cache one immutable source buffer per font resource and share it across sizes. Weak references release the bytes after the last dependent font closes.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/01-share-font-source-bytes) · [Series commit](https://github.com/Alexal88/vcmi/commit/2406b66f953ddbef4cabf1ec8623523b9d75f615) · Prerequisites — · +24 / −6

### 02 · [Redraw the battle queue only when visible state changes](https://github.com/Alexal88/vcmi/commit/8f5063cfb3d8de21d5970e88c32da9e1a64d9ce7)

Compare visible stack properties and redraw the queue once when its presentation changes. Keep unchanged updates from triggering redundant rendering.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/02-redraw-battle-queue-on-change) · [Series commit](https://github.com/Alexal88/vcmi/commit/0a0304c0a66d975b03f8c7ae7573b3dd4bbd525f) · Prerequisites — · +91 / −15

### 03 · [Borrow memory-backed font streams in SDL_ttf](https://github.com/Alexal88/SDL_ttf/commit/acb409fedff74c78abe453faa1b02133d6e191d5)

Let FreeType read an existing memory-backed SDL stream directly. Retain the callback path for other streams. Build this change in SDL_ttf separately and use 01 to share the backing buffers across font sizes.

[SDL_ttf fork](https://github.com/Alexal88/SDL_ttf/tree/vcmi-3.2.2) · [Pinned 3.2.2 source](https://github.com/Alexal88/SDL_ttf/tree/86e8177136780a014fc66f2d9dc5553fb00f4284) · Separate library build required for this change.

## Apple builds, audio and redraws

### 04 · [Add an unsigned iOS Ninja build path](https://github.com/Alexal88/vcmi/commit/304e2483e9fc3c23b4496f82033683643d1c7e6c)

Enable Objective-C and Objective-C++ for an unsigned iOS package built outside Xcode. Preserve the existing Xcode build path.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/04-add-ios-ninja-build-path) · [Series commit](https://github.com/Alexal88/vcmi/commit/a3b49a4c96f3d8aeb52831a3f2f2f914698496fe) · Prerequisites — · +34 / −7

### 05 · [Keep iOS log domains alive during concurrent writes](https://github.com/Alexal88/vcmi/commit/db97b86dbcadae4032e016993d4cce66593c3ffe)

Protect the os_log domain table against concurrent access and retain its entries through process shutdown. This avoids invalidating domains while logging threads may still use them.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/05-keep-ios-log-domains-alive) · [Series commit](https://github.com/Alexal88/vcmi/commit/5770dd3fb658eef75482ea8e5b7ef36736fac398) · Prerequisites — · +13 / −8

### 06 · [Stream standalone music files](https://github.com/Alexal88/vcmi/commit/9389fb7e8e8a1c5053ecdbdef44ac4a701386df1)

Read standalone music files through streaming inputs and detach the previous input before releasing it. Keep archive-backed tracks on their existing playback path.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/06-stream-standalone-music-files) · [Series commit](https://github.com/Alexal88/vcmi/commit/f352996f9e96a5bec1c79ac8ba435b832740c8e1) · Prerequisites — · +77 / −8

### 07 · [Reduce hero panel updates during long movement](https://github.com/Alexal88/vcmi/commit/38906c3701944565609430f07ea0e567877432bf)

Refresh the movement indicator separately and defer full hero panel work on eligible iOS movement steps. Retain normal panel updates when movement ends or changes state.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/07-reduce-hero-panel-updates) · [Series commit](https://github.com/Alexal88/vcmi/commit/31a273b7f0223357df63b6dff6f2391df84bdd7c) · Prerequisites — · +67 / −6

### 08 · [Validate cached tiles before clearing occupied object cells](https://github.com/Alexal88/vcmi/commit/5187dfb9292a15b42ec73d76c0a6c4fbbb571a06)

Resolve an object's known map cells to matching ring-cache slots before clearing them. Account for hero and boat occupancy when updating the affected tiles.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/08-validate-occupied-object-cache-tiles) · [Series commit](https://github.com/Alexal88/vcmi/commit/a339006aa85d7488ab03f6ef85523d9a2f602eba) · Prerequisites — · +44 / −18

### 09 · [Upload only damaged SDL3 software-rendered regions](https://github.com/Alexal88/vcmi/commit/7487ad252acfb9216ea0bb7cf86c5b552338a14f)

Track damaged areas of the software canvas and upload their prepared pixels to the texture. Keep a full upload for render mode changes.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/09-upload-damaged-sdl3-regions) · [Series commit](https://github.com/Alexal88/vcmi/commit/f808160acefdd3636da6fbfb4670fcb8f910e8ea) · Prerequisites — · +315 / −18

### 10 · [Evict inactive SDL3 sound effects safely](https://github.com/Alexal88/vcmi/commit/0030d25c4faeb09dfeb3ea7dfa422a291a690191)

Allow sound effects no longer used by the player to be evicted safely. The shared cleanup path is wired separately with unit 28.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/10-evict-inactive-sound-effects) · [Series commit](https://github.com/Alexal88/vcmi/commit/b7ea3dc7f8afdc35d8a2c81ddd5115dcc0e41379) · Prerequisites — · +104 / −2

## Memory, pathfinding and saves

### 11 · [Track process memory and reserve concurrent allocations](https://github.com/Alexal88/vcmi/commit/008c4f245fb24f8886f70387602c4485d99efe16)

Add a shared memory snapshot with source and age, plus accounting for concurrent reservations and their release. Represent unknown headroom separately from measured capacity.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/11-track-process-memory-reservations) · [Series commit](https://github.com/Alexal88/vcmi/commit/bed071ea36d1aafaf89aba480bcb0a87b01b1875) · Prerequisites — · +424 / −0

### 12 · [Throttle low-yield memory cleanup passes](https://github.com/Alexal88/vcmi/commit/fedd83b9767a24f2c9d1f1241925aca8b6ae3dff)

Limit repeated cleanup scans when recent passes reclaim little memory. Allow urgent scans after a new system warning or when a required allocation is at risk.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/12-throttle-low-yield-cleanup) · [Series commit](https://github.com/Alexal88/vcmi/commit/bfc68f78a1a4da8e957f36b47bf03c2a7c394fc4) · Prerequisites 11 · +126 / −0

### 13 · [Calibrate iOS memory headroom and handle pressure warnings](https://github.com/Alexal88/vcmi/commit/ee07760babe37dce85dd81fc494bbcd58b43a9d0)

Read available process memory from iOS where supported. On older systems validate local calibration against device and OS metadata. Feed SDL pressure warnings into the shared budget.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/13-calibrate-ios-memory-headroom) · [Series commit](https://github.com/Alexal88/vcmi/commit/2600ed19fdba6442810b63d32bca7966fd3d7580) · Prerequisites 11 · +150 / −0

### 14 · [Allocate AI path nodes from a reusable block pool](https://github.com/Alexal88/vcmi/commit/c738563e33ddb329daf0463db068dd34645ee3d5)

Grow the sparse path-node pool in blocks and account for its memory reservation. Release nodes safely and refresh reference generations without changing path selection.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/14-pool-ai-path-nodes) · [Series commit](https://github.com/Alexal88/vcmi/commit/2ced789608c243af9f528edbf11b360f22542ecc) · Prerequisites 11 · +189 / −10

### 15 · [Release AI working grids after each turn](https://github.com/Alexal88/vcmi/commit/61831057da69787de2f7cf7ff963c4449f3d19fc)

Return unused dense pathfinding grids after an AI turn and reclaim dependent nodes and graphs under memory pressure. Keep active search state available until its work is complete.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/15-release-ai-working-grids) · [Series commit](https://github.com/Alexal88/vcmi/commit/9d83aed7c3b7dcd5cccf1fc5505db89ce4ef5eb8) · Prerequisites 14 · +68 / −0

### 16a · [Write stored save chunks into the final buffer](https://github.com/Alexal88/vcmi/commit/9f71c9dca866c4807a7ab613081440e5709e1c94)

Support stored and fast compression modes while retaining the save container and checksum. Write stored chunks directly into the destination buffer to avoid an extra full-size copy.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/16a-write-stored-save-chunks-in-place) · [Series commit](https://github.com/Alexal88/vcmi/commit/92ca550eebc5859ef92608246a75b0efa3ef3df1) · Prerequisites — · +85 / −17

### 16b · [Select compression and initial capacity for autosaves](https://github.com/Alexal88/vcmi/commit/297db512c72c52b62d9427bb63d064ee02864d50)

On calibrated iOS devices use fast compression for numbered autosaves and store the GAME chunk uncompressed before visits. Use the previous visit save size when headroom permits and preserve manual save compression.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/16b-select-autosave-compression-and-capacity) · [Series commit](https://github.com/Alexal88/vcmi/commit/6d3b53a091ae6fe2062d08c6aa260d9dab61ca70) · Prerequisites 16a, 13 · +57 / −3

### 17 · [Reduce memory use in the manual save window](https://github.com/Alexal88/vcmi/commit/3cfa87965949a7df06da7fb2beb9cded1ec27ca7)

Omit the expensive background and preview in the save window when memory is constrained. Leave the load window presentation unchanged.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/17-reduce-manual-save-window-memory) · [Series commit](https://github.com/Alexal88/vcmi/commit/f37d4ff691955b4b4d725fd74b893b3b5be3a540) · Prerequisites 13 · +58 / −8

## Map animation and graphics caches

### 18 · [Synchronize map animations with displayed frames](https://github.com/Alexal88/vcmi/commit/32e1d59e7f454db50a8aa23c4624a221fe908d88)

Pause ambient animation on eligible movement frames. Finish map animations only after the frame is displayed and guard against duplicate completion.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/18-sync-map-animations-to-frames) · [Series commit](https://github.com/Alexal88/vcmi/commit/9b2edf60f12ee446decc41a05994ca700a34975e) · Prerequisites — · +90 / −3

### 19 · [Release map resources that have not been displayed recently](https://github.com/Alexal88/vcmi/commit/494756a4214b92a6b19248419beb724830c542c2)

Drop map-held references to images and animations that have not been shown recently, with a shorter retention period under memory pressure. Keep resources available while they remain in use.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/19-release-stale-map-resources) · [Series commit](https://github.com/Alexal88/vcmi/commit/bf614f5080ee32fc72e9907b414530aa5949cdfa) · Prerequisites 13 · +47 / −7

### 20 · [Bound the SDL3 text texture cache](https://github.com/Alexal88/vcmi/commit/2cc5b5d4448a801e3938333093a901b2b4dfc7f6)

Account for text textures and cap the cache on calibrated iOS devices at the lesser of 1% of the process limit and 6 MiB. Keep in-use entries alive and scale cached text to the target canvas.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/20-bound-sdl3-text-cache) · [Series commit](https://github.com/Alexal88/vcmi/commit/e3cd3915378a0a86c9f56ab2538e323e83a9126e) · Prerequisites 13 · +85 / −20

### 21 · [Track SDL3 GPU texture lifetimes](https://github.com/Alexal88/vcmi/commit/06e2faf744db80235d99ed941e842356bf78851e)

Register textures at creation, associate them with renderer generations, and defer destruction to the correct thread. Cover the affected texture creation sites.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/21-track-sdl3-gpu-texture-lifetimes) · [Series commit](https://github.com/Alexal88/vcmi/commit/d65b1b0c3a3b791c6fa49d85b477848cb7e5a254) · Prerequisites — · +62 / −32

### 22 · [Retain images that were actually rendered](https://github.com/Alexal88/vcmi/commit/74bb2d03b55703ad284c078058ada0f986a91f41)

Track image use by frame and identity, protect fresh and in-progress variants, and update cache accounting after publication. Permit an image to be reused after it becomes eligible again.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/22-retain-rendered-images) · [Series commit](https://github.com/Alexal88/vcmi/commit/c9bb9106d1d5de2ea8e6d897b96a6c084f374cf6) · Prerequisites — · +249 / −91

### 23 · [Defer repeated map tile rendering after allocation failure](https://github.com/Alexal88/vcmi/commit/8eadeebecfe6426be5d8c4cad2492e1444f55fb5)

Distinguish pending upscales from memory deferrals. Delay tile retries by 250 ms after a memory deferral and avoid allocating a scratch copy during the delay. SDL2 reports only pending upscales.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/23-defer-map-tile-rerender) · [Series commit](https://github.com/Alexal88/vcmi/commit/473050215cbf8a10c671a15a58d6bcbd5fb68344) · Prerequisites — · +52 / −21

## Image allocation and fallback

### 28 · [Add shared resource cleanup before allocation](https://github.com/Alexal88/vcmi/commit/1b5bfb53ac6c73e2d28bc4503ce11568c2b954a9)

Reclaim idle text, DEF, image and audio resources before costly allocations. Preserve recently drawn images during routine scans. Patches 24 and 25 add the HD cache and deferred surfaces to this path.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/28-add-shared-resource-cleanup) · [Series commit](https://github.com/Alexal88/vcmi/commit/f26830e538cca496fd3581f7a9640caaa007e65e) · Prerequisites 10, 12, 20, 21, 22, 23 · +159 / −2

### 24 · [Budget transient memory for DDS decoding and HD image rotation](https://github.com/Alexal88/vcmi/commit/9ee10d738d9607ea2fdead2f79a821d736c4dab0)

Reserve space for decoding, recolouring and rotation before allocating temporary image buffers. Let the shared reclaimer evict unused HD entries.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/24-budget-dds-and-hd-images) · [Series commit](https://github.com/Alexal88/vcmi/commit/dfe1291745c0a6bb61057ead8b8b4ad6c0979355) · Prerequisites 28 · +260 / −105

### 25 · [Handle SDL3 image creation and scaling failures](https://github.com/Alexal88/vcmi/commit/ed21cf62ec732cf5b81bf30f42e9f31cc26fdbec)

Check surface, palette, texture and scaling allocations, release partial results and drain deferred surfaces on the render thread. Pair with 26 for the matching high-resolution fallback path.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/25-handle-sdl3-image-failures) · [Series commit](https://github.com/Alexal88/vcmi/commit/bd28e68f0255976c7823830275f2527fc3f89945) · Prerequisites 24 · +396 / −141

### 26 · [Coordinate image quality reduction and HD recovery](https://github.com/Alexal88/vcmi/commit/12772ec0106930593f9b5e76906d19e16a25a739)

Check layer readiness and memory before generating higher-resolution artwork. Keep native layers, player colours, shadows and effects available while upgrades are deferred. Retry when headroom recovers.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/26-coordinate-image-quality-recovery) · [Series commit](https://github.com/Alexal88/vcmi/commit/fcc4b72872d45fd02bc0f2c990b3f4d5c25475fb) · Prerequisites 25 · +444 / −132

### 27 · [Retry deferred image scaling at the requested size](https://github.com/Alexal88/vcmi/commit/9afcf6d6c69ebe6d80489b40dd38a186994176a9)

Remember the target dimensions and algorithm when a scaled image cannot be completed. Retry after a delay when memory permits and guard against recursive canvas construction.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/27-retry-deferred-image-scaling) · [Series commit](https://github.com/Alexal88/vcmi/commit/674f1489dae4fed32edca3c07be4111623f287f5) · Prerequisites 26 · +90 / −8

## Motion rendering and hidden views

### 29 · [Add a shared raster profile for motion rendering](https://github.com/Alexal88/vcmi/commit/3ceae2fa77bbd4df63617c2270a3bd91aef58661)

Define a motion raster profile and an intermediate canvas sized in pixels. Check that the active render target supports the profile before using it.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/29-add-motion-raster-profile) · [Series commit](https://github.com/Alexal88/vcmi/commit/a5ebc5ce6a5fe69898892b94dc300aa9fea261e0) · Prerequisites 13, 21 · +91 / −4

### 30 · [Lower map raster detail while units move](https://github.com/Alexal88/vcmi/commit/ad9b5f9a6848be93f837cffd1a34a547b4b63130)

Use a reduced raster profile during hero movement and visible opponent steps, then restore detail after movement. Keep manual scrolling outside the motion mode.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/30-lower-map-detail-during-motion) · [Series commit](https://github.com/Alexal88/vcmi/commit/c07d0b9437d7178245b7c5d74003c51779be9fa2) · Prerequisites 18, 29 · +125 / −11

### 31 · [Lower battlefield raster detail during animations](https://github.com/Alexal88/vcmi/commit/642222bdad5c3c851fa7eb95975c50a062ecbe13)

Apply the reduced raster profile to compatible battlefield animations and account for scale when rendering stacks. Restore the normal profile after movement.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/31-lower-battle-detail-during-motion) · [Series commit](https://github.com/Alexal88/vcmi/commit/986a6d921c6b1a8fd1becdeacbbb76a345136d49) · Prerequisites 29 · +192 / −45

### 32 · [Release hidden map resources during battle and town views](https://github.com/Alexal88/vcmi/commit/1bf228d3c0ade5c8460b230cbbca1850f3cdca0c)

Retain the last frame while temporarily releasing recoverable map resources during battle or town views. Restore the map on return and trigger town cleanup only under low headroom.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/32-release-hidden-map-resources) · [Series commit](https://github.com/Alexal88/vcmi/commit/3bb82b5e39cb531794967b1526fc85cc86cf149c) · Prerequisites 28, 30 · +242 / −11

## Session lifetime and recovery

### 33 · [Retire gameplay sessions before releasing state](https://github.com/Alexal88/vcmi/commit/cc0bb8105484ca3747fed6bb0bd976a4da3ee03e)

Tie auto-battle work to its game session and reject late requests. Drain in-flight callbacks before destroying gameplay state, releasing the interface lock while waiting.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/33-retire-gameplay-sessions-safely) · [Series commit](https://github.com/Alexal88/vcmi/commit/cc8aff6817848906a89d77f3e3f84fbf54610d82) · Prerequisites — · +201 / −50

### 34 · [Return to save selection when local recovery fails](https://github.com/Alexal88/vcmi/commit/d018b3e9d316bf194d16f9d8c545eafb586cdece)

Recheck headroom after emergency cleanup in eligible local games. If pressure persists, retire the session and show the load screen without saving or loading automatically. Unsaved progress can be lost.

[Topic branch](https://github.com/Alexal88/vcmi/tree/mini2/34-return-to-save-selection-on-memory-failure) · [Series commit](https://github.com/Alexal88/vcmi/commit/9face486248b08156f06fcf8fe66daf172985231) · Prerequisites 28, 33 · +276 / −8
