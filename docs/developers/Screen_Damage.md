# Software-screen uploads

`ScreenDamage` accumulates one bounded union of physical pixel writes. Canvas
copies and subcanvases share the same screen-owned tracker. Known solid fills,
canvas copies, scaled canvas copies and points contribute conservative bounds.
Text, arbitrary images, video, filters and other operations without an explicit
write-bounds contract invalidate the full screen. This fallback is intentional:
widget bounds and image metadata alone do not prove where a renderer writes.

SDL2 and the SDL3 software-screen path upload only that union. The source pointer
starts at its first pixel while retaining the original surface pitch; screen
buffers are explicitly ARGB8888. Buffer creation/replacement invalidates the
complete texture even when dimensions did not change. Failed uploads retry a
full image. Colour conversion retains the previous full-upload path and leaves a
full invalidation for the next unfiltered frame. SDL3 render targets draw
straight into GPU layers and do not use software upload damage.

Large unions use the complete upload. The mechanism changes transfer bounds,
not painting order, image quality or save data. `ScreenDamageTest` covers clipping,
bounded randomized writes, buffer replacement, Canvas sharing and actual pixel
results on both software backends. Hardware GPU timing and iOS acceptance must
be measured separately; reduced upload area alone is not a frame-rate result.
