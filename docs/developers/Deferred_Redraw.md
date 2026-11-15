# Deferred redraws

`WindowHandler::RedrawBatch` coalesces the nested widget refreshes of a resource
or garrison callback into the next frame. It does not suppress model updates,
hero movement-point changes, window creation, or save operations. The batch
lifetime must remain inside the interface-lock scope.

A queued widget is not an opaque clipping contract: widgets can blend, paint
outside `pos`, or be covered by popups and overlays. Pending redraws therefore
request one whole-stack composition, rather than painting a widget and then
blending the overlay twice. Local clipping can be added only with an explicit
opaque-bounds contract. A redraw requested during composition survives for the
next frame. Destruction cancels queued raw pointers before they can be painted.

`LocalizedRedrawTest` compares pixels with the full composition, checks
reentrant invalidation and batch paint counts on both SDL backends. This removes
redundant callback paint work; it does not establish a whole-game frame-rate gain.
