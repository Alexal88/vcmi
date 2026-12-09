# SDL3 asset retention

The SDL3 cache retains assets by identity and uses actual draws to update recency once per image per frame.

- An animation can keep an image alive after cache eviction. Drawing that image re-admits it, including rebuilt variants.
- Assets drawn in the current or last completed frame are protected from ordinary LRU reclamation.
- Cold LRU retention uses the larger of the configured budget and the largest unique source-draw working set measured in one completed frame. The capacity floor survives composed-cache frames with no source draws and GUI-only updates. It does not sum working sets across frames. A larger earlier scene can therefore leave a larger capacity until the renderer is destroyed; an LRU source can still be reclaimed when a pan exceeds that capacity.
- At the next frame boundary, accounting includes textures and flips created by the completed draw. Other retained assets are remeasured every 250 ms, including asynchronous results that finished while off screen.
- Reclamation runs on the rendering thread under the frame interface lock. Pending entries are deduplicated by identity; re-admission cancels pending reclamation. Unfinished asynchronous variants defer reclamation until a later frame. Size sampling returns the last complete measurement while any variant is loading, after checking the worker's atomic publication flag.
- Reclamation preserves the original 1x source and permanent palette-animation images. The retention budget limits cold assets; [process-memory admission](Process_Memory_Admission.md) can reclaim idle derived layers below that budget and reset its historical capacity floor.
