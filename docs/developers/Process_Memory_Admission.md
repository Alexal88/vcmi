# Process memory on iOS

`MemoryBudget` checks available memory before optional image work. Each reservation counts against concurrent requests until its owner releases it. The renderer can reclaim idle [cached assets](SDL3_Asset_Cache.md), text textures, DDS sheets and sounds on the render thread. A refused upscale can use the native image until a later retry.

## Device calibration

iOS 13 and later provide live headroom through `os_proc_available_memory()`. When that value is unavailable, the budget can subtract the process footprint from a device-specific estimate.

On iOS 12, use a Jetsam report for this device and OS build. Verify the terminated process UUID against the app that produced the report and check that its reason is `per-process-limit`. Multiply its resident page count by the report’s page size to estimate the limit.

Store the result in the device-local `config/memory-limit.json` file. Exclude it from profile and save synchronization. The following example illustrates the format.

```json
{"schema":1,"reason":"per-process-limit","model":"iPad4,5","osBuild":"16H88","limitBytes":536870912}
```

The loader rejects files larger than 4096 bytes, mismatched model or OS build, and limits outside the range from 64 MiB to physical RAM. A valid calibration reserves one eighth of the estimate for other work. iOS can still terminate the process under memory pressure.

## Runtime behavior

- Missing or stale measurements cannot authorize optional iOS upscales. Required sources remain available through their normal load path.
- A calibrated iOS profile enables reduced resolution during movement and battle animations. The normal rendering path resumes afterwards.
- Before a battle or when opening the town hall under pressure, the renderer can discard temporary map resources and keep the last published frame.
- The client checks headroom again after emergency reclamation. If headroom stays critically low during eligible local gameplay, it ends the session and opens the load screen. Unsaved progress can be lost.
- On calibrated iOS devices, before-visit saves use zlib level 0 for game data and level 1 for the header. Numbered autosaves use level 1 for both. Faster saves can require more disk space. Manual saves keep their existing compression.
