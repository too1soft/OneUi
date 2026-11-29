# Effects finish review — 2026-09-28

Scope: current uncommitted effects changes in `oneui-renderer-check`; read-only source and initial light-wide/dark-narrow screenshot inspection. No implementation changes or builds performed. Prior SDK ABI-count failure is outside this change and is not attributed to it. The first screenshots predate the already-planned shorter switch caption and removal of the nested Section; those known visual fixes are not repeated as findings.

## Must fix

### P1 — Closing Reveal can regain keyboard focus through its parent

`src/core/reveal.cpp:15` clears the Reveal's focused child, but leaves the Reveal focused in its parent's focus chain while its close animation keeps `visible()==true`. `include/oneui/controls/reveal.h:25-31` gates direct focus requests and mouse input only. A parent View with an input inside Reveal focused before close still obtains Reveal from `View::activeFocusChild()` (`src/core/view.cpp:10-14`, `570-572`). A Tab during the closing animation is forwarded to the inherited `View::onKeyDown()` (`290-294`), which calls `focusNext()` and focuses the now-closing input again. The public `focusFirstLeaf`, `focusLastLeaf` and `onFocusChanged(true)` routes also lack the open guard.

Fix: gate keyboard and all focus-entry routes on open/interactable state, or clear the focused status in the outer focus chain so parent traversal advances outside. Add a regression driven through a parent View: focus the input, close Reveal with an active scheduler, send Tab before animation completion, verify focus moves to a sibling and text/IME cannot enter the closing subtree. Existing tests only check direct `requestFocus`, `hitTest` and `isFocusable`, so they do not exercise this path.

### P2 — A fully expanded Reveal clips dropdown menus but still allows their invisible hit regions

`src/core/reveal.cpp:53` clips to the wrapper frame unconditionally, even at progress 1. A Select used as the retained child (or inside a Column child) paints its popup beyond that frame via the existing `paintsAboveSiblings` mechanism. The popup is permanently clipped by Reveal, while `Reveal::hitTest` delegates to `View::hitTest`, which includes popup overflow. Users can therefore click menu rows that are not painted. The same unconditional clip cuts child outer shadows at the wrapper edge.

Fix: the settled open state should paint the normal subtree without an extra clip. During transitions, define and enforce a consistent popup/input policy (e.g. clear popup interaction and gate input until the reveal is fully exposed, or clip hit regions to the same bounds). Add a Select-in-Reveal regression for fully open painting and transition-time hit testing.

## Scope gap to resolve or explicitly bound

### P2 — Paint bounds do not propagate through non-clipping containers

`src/core/view.cpp:138,156` now culls children by `paintBounds`, but plain View still inherits frame-only bounds and Stack's new override (`include/oneui/layout/stack.h:71`) includes only its own StyleBox. For a shadowed button at a nested Column edge, a damage clip intersecting only the shadow outside the Column frame causes the whole Column to be culled before the button's expanded paint bounds are consulted. This means the new dirty-region expansion is not sufficient for nested composition. The problem already existed with frame-only culling, but the promised shadow-bound correctness remains incomplete.

Fix: aggregate visible descendant paint bounds in containers that do not clip; keep Scroll/Reveal transition clipping boundaries explicit. Add a RecordingCanvas clip test with a shadowed grandchild and a clip lying wholly outside the intermediate View/Column frame.

## Positive evidence and delivery limits

- Real Skia inset shadows replace the old stroke approximation, including offset, spread, blur and rounded clipping.
- Multi-stop gradients preserve normalized stops, interpolate omitted positions, allow repeated positions, and reject malformed/decreasing positions.
- CSS shadow removal uses explicit `shadowsSpecified`, and style replacement remains transactional in the Mount path.
- The demo uses optional effects and restrained defaults. Light/dark initial screenshots preserve the existing native layout and readable hierarchy; the review does not request a visual redesign.
- Shadow retarget lists are bounded; Reveal retains its subtree and uses the existing frame scheduler. Existing tests cover 1,000 retargets, hot style replacement, direct close focus clearing, reduced motion and stable subscriptions.
- CPU/GPU numbers, final screenshot confirmation, actual system DPI switching, and real IME candidate-window behavior were not independently rerun by this reviewer. Report measured evidence and those limits separately. Gradient stops are not animated; lift is shadow elevation rather than geometry translation; custom Canvas fallbacks do not implement inset or opacity.

Verdict: hold final completion for the two Reveal interaction fixes; close or accurately bound the nested paint-bounds gap before claiming shadow redraw correctness.

## Follow-up code confirmation

The subsequent source diff closes all three paths above:

- Reveal centralizes `acceptsInput()` and gates focus entry, keyboard dispatch, active focus child and pointer/popup routing throughout transitions. The new parent-routed Tab regression exercises the previously missing path.
- Settled-open Reveal paints without its own clip, while transition-time interaction is gated. A Select popup regression checks overflow hit regions and absence of the Reveal clip.
- View and Stack aggregate visible descendant paint bounds; Scroll keeps its clipping boundary. A shadowed grandchild with a damage clip outside its intermediate View frame is covered.
- The additional uppercase gradient consumption-check bypass was also corrected and has a negative test.

Code-review verdict after this bounded confirmation: **no remaining blocking findings in the reviewed diff**. Parent task must still confirm the newly added regression results and final screenshot batch; this reviewer did not independently execute builds, benchmarks or native interaction. The initial findings above are retained as an audit trail and are now resolved in source.
