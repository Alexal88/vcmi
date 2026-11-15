# Map asset ownership

`MapRendererObjects` retains object animations and standalone attack images for one completed map-view update.

- `IRenderHandler` supplies assets through its existing interface and must outlive the renderer. Backend cache policy remains independent of map ownership.
- `prepareFrame()` clears per-pass object memos and marks retained asset entries unused. It does not release previous-view assets while the next view is being scanned.
- Animation/image getters mark their entries used. The checksum pass resolves body, shadow, player color, hero/boat flag and boat waves owners once per object/group, including tiles whose cached pixels need no repaint. It marks an already retained attack image without loading an image solely for retention.
- `finishFrame()` clears transient image references and drops unused entries after every tile in the update has completed. Call it on the rendering thread under the same interface lock as the scan and draws.
- `MapViewCache::update()` supplies the visible-window boundary. Map export uses one boundary per completed strip, so its owner set does not grow with all previously exported rows.
- Dropping an entry releases only this map renderer's `shared_ptr`. Another visible object sharing the same asset, another view, a backend cache or an external pinned owner can keep it alive. No image buffers are invalidated through this path.
- If a pass throws before completion, no sweep runs. A later completed pass replaces its marks. Object/group memos remain valid only while the context and animation clock stay constant during the pass.
- Frame preparation and pruning are linear in the previous/current owner set; per-asset map lookup is logarithmic. Assets returning after release load through the normal renderer path.

This is an owner-count bound tied to the current view, not a process-memory limit. Terrain, roads, rivers, fog, fixed debug overlays and other owners retain their existing lifetimes. Both SDL backends use the existing `video.assetCacheSize` policy for decoded-asset retention; this path adds no cache-size setting or quality change.

`MapAssetOwnersTest` exercises production `MapRendererObjects` checksum/render calls through the existing rendering interface: offscreen release after a completed scan, checksum-only static and boat layers, aliases, external pins, reload and attack-image pixel equality after reload. Run the client test target with `--gtest_filter=MapAssetOwnersTest.*` for both SDL backends. Software surface tests do not establish GPU presentation, process-memory savings or frame-time improvements.
