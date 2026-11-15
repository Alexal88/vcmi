# Process memory

`MemoryBudget` combines current-process observations with pending allocation reservations; it does not guarantee that an OS allocation will succeed.

- `MemoryBudget::instance()` is shared by consumers in one address space. A mobile client and in-process server use this instance; a separate desktop server has its own instance. Releasing another process's cache does not increase this process's headroom.
- `ProcessMemorySample` records optional byte counts, a source for each count, and a monotonic sampling time. `ProcessMemoryObservation` adds validity, pending reservation bytes and the current warning epoch. Unknown and stale headroom do not indicate memory pressure or known allocation safety.
- The default provider samples Apple process footprint with `task_info`. On iOS 13 or newer it also samples `os_proc_available_memory` under a runtime availability check. Older iOS and macOS have unknown headroom. Other platforms currently return explicit unknown values; physical RAM and system-wide free RAM are not substitutes for process headroom.
- Native admission samples only headroom; it avoids a Mach footprint query for each allocation because footprint does not determine headroom. `observe()` still samples the full native observation. Injected providers retain the same observation and admission calls.
- Providers and clocks supplied to an instance must be thread-safe. The provider runs without the budget mutex. Admission retries a changed reservation epoch for fresh known headroom so a sample taken before another reservation commits cannot silently spend the same capacity. Inconsistent known observations after bounded retries are denied. Unknown headroom still charges pending bytes atomically; epoch contention alone does not turn unknown into denial.
- `tryReserve(bytes)` returns a move-only ticket. `Granted` means the fresh reported headroom covers safety margin, outstanding tickets and this request. `Denied` means the request cannot be admitted from a consistent observation or cannot be represented in accounting. `Unknown` preserves existing bounded allocation paths without asserting safety. Both granted and unknown nonzero tickets count pending bytes until moved from or destroyed. Owners must handle denial before committing game actions and retain their ordinary allocation-failure handling for every result.
- Zero-byte requests succeed without a charge. The safety margin is an explicit constructor input, not a physical-RAM-derived process limit. No calibration from one device becomes a platform default.
- Native memory warnings call `notifyPressureWarning`. A coordinator serves affected owners, then acknowledges the observed epoch. Acknowledging an older epoch cannot consume a newer warning. No automatic graphics-quality change is made here.

`MemoryReclaimer` holds an owner callback, without a global registry or retained owner pointer.

- Its owner invokes `budget.reclaim(reclaimer, additionalBytes)` synchronously at a safe thread and lifetime boundary. The callback runs outside the budget and owner-cache internal locks and must remain bounded. The caller keeps the reclaimer alive until the invocation returns. Renderer reclaim runs on the rendering thread under the interface lock that serializes draws and asset access; it does not take game-state or AI locks.
- The callback receives a deficit in bytes. A zero request accompanying a warning means the target is unknown; release only currently rebuildable, unpinned data. Active media, live path consumers and renderer objects still in use remain owned and pinned.
- The returned count describes released allocations; it does not increase measured OS headroom. Subsequent admission samples the provider again.
- A zero result suppresses further empty scans for that owner until `notifyReclaimableChange` or a new warning. Sampling timestamps and frame counts do not advance this epoch. Owners notify after publishing reclaimable data or releasing a pin. Publication during a callback also permits a later attempt.
- Recursive or concurrent entry into the same reclaimer returns without another callback. Other owners remain independent. Callback exceptions propagate and release the active-call guard.

Tests construct independent budgets with fake providers and clocks. No test-only global enable flag or platform bypass is needed.
