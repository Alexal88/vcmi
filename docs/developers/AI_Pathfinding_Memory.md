# AI pathfinding memory

Nullkiller2 retains sparse path nodes between planning generations and releases their capacity only at an owner boundary where previous paths are invalid and all pathfinding workers have joined.

- `AIPathNodePool` allocates node payload only for occupied tiles. The fixed tile lookup and accessibility arrays remain allocated for the map lifetime. `storageOrder` derives from the tile index and logical slot, preserving tie order independently of addresses or allocator scheduling.
- An INITIAL `AINodeStorage::initialize` begins a new generation after the preceding synchronous pathfinding call has returned. A process warning permits releasing retained TBB node segments and per-tile pointer-vector capacity at this boundary. A warning never frees the active generation immediately.
- Each pool remembers its observed warning epoch. A new epoch is serviced once at that boundary even if the renderer/audio coordinator already acknowledged the global warning. The same epoch does not repeatedly drop later warm generations.
- `AIPathfinder::releaseWorkspace` is an explicit owner operation after consumers are invalidated and workers joined. It clears graph paths and advances the existing storage generation while releasing retained node capacity. It does not replace storage with a new object whose generation restarts at one.
- `AIPathSummary` is a borrowed reference. Its generation is checked before its node pointer is dereferenced. A summary from before release remains invalid after the next planning pass.
- Allocation admission uses the shared process `MemoryBudget`. TBB segment and segment-table allocation requests retain the existing cache-aligned allocator; initial tile/accessibility arrays and tile pointer-vector growth also reserve their known requested byte sizes. Tickets cover allocation in flight and release on success or exception. These counts do not measure allocator overhead or total process RSS.
- Pointer-vector growth learns a small capacity hint (1, 2 or 4) from earlier occupied tiles in the same generation. Unvisited tiles allocate no pointer payload; the hint resets each generation. If headroom cannot admit optional preallocation, growth falls back to the minimum required slot before reporting failure.
- Unknown headroom preserves existing bounded allocation paths. Known denial raises an allocation failure. Neither physical RAM nor a fixed device limit supplies process headroom. Reported freed capacity does not establish that OS headroom increased.

Workspace allocation failure is distinct from failure in an unrelated AI cache.

- `AIPathfinder::updatePaths` translates allocation failure after pathfinding locals and synchronous TBB work unwind. Recovery belongs to the gateway after game-state and AI locks have been released.
- The gateway may reclaim and retry once only before any command-capable turn phase begins. The action latch is conservative: task execution, marketplace trading, artifact operations and the first-day map-reveal command prevent a later replay even if a phase ultimately sent no command.
- Post-action or unrelated allocation failure stops planning without replaying commands or loading a save. Cancellation waits for pending visits, movement, dialogs and battles under the usual game-state lock handoff, then rechecks interruption and turn/player state before at most one new EndTurn request. A request that cannot be allocated leaves the server turn unresolved and is reported as such; it is not successful AI completion.
- Interruption and termination retain the existing cancellation path. No renderer, audio or graphics-quality mutation is performed by this owner.
