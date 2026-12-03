# Native Editor UI Reference

**Reference captured:** 2026-11-27  
**Source screenshot:** User-supplied portrait editor screenshot (692 × 1536 px).  
**Persistent source copy:** ChatGPT Library — `/NairoClip/Design References/Editor UI Reference 2026-11-27.png`.

## Authority

- This screenshot is the visual/layout reference for the NairoClip native editor.
- The NairoClip repository source remains the authority for the actual feature inventory, button semantics, event handlers, and command wiring.
- Do not infer or replace feature behavior from icon appearance alone.

## User scope clarification (2026-11-29)

The saved screenshot is the complete editor UI specification, not a starting point for a redesign. Native migration must reproduce the screenshot as-is. The **only permitted visual/layout planning area is the bottom first-/second-level tool-category toolbar**.

- Do not resize, reposition, restyle, replace, add, or remove any control outside that bottom category toolbar.
- Do not change the top share/export controls, preview frame or expand control, quick-action circles, timeline/ruler/readout, track controls, playhead, transport buttons, spacings, or region heights.
- The bottom category toolbar may use horizontal scrolling to expose the repository's complete L1/L2 feature inventory. Keep its placement and allotted region from the screenshot; do not borrow space from other regions.
- L1 categories and L2 actions must follow the existing repository feature definitions and order. Every L2 action must remain within the native Compose route: immediate actions use an available native command, panel actions open native L3 UI, and actions without a native command show a disabled presentation-only native panel rather than falling back merely to display a WebView panel. Keep legacy fallback for runtime actions outside this L2 presentation layer until their native command paths are complete.
- The reference PNG is immutable. Never edit, crop, redraw, overwrite, or replace it.

## Layout invariants

Unless the user explicitly changes them, preserve the screenshot's:
- top share/export row;
- preview frame size, position, aspect ratio, and surrounding spacing;
- quick-action strip position, order, and overall alignment;
- timeline ruler, tracks, playhead, transport row, and bottom tool-category region;
- dark background, restrained contrast, and existing visual hierarchy.

The toolbar button count may change only as needed to expose the complete feature inventory discovered in the repository. Do not redesign or rearrange other regions to accommodate it.

## Quick-action button geometry

**All quick-action buttons must use one consistent circular visual diameter, calibrated to the AI button shown in the reference screenshot.** This applies to every quick-action item, including add, home, navigation/jump, marker, render, curve, hash, image, AI, undo, and redo controls.

Implementation requirements:
- equal width and height for every button's visual container;
- circular shape, not oval or pill-shaped;
- identical outer diameter and consistent center alignment;
- consistent spacing between button centers;
- icons centered independently of label or hit-target sizing;
- preserve accessible touch targets without changing the visible circle diameter.

## Additional known visual constraints

- Preview expand control remains a true circle.
- Timeline ruler tick marks remain short enough not to obscure the time labels.
- Transport scissors icon is a single scissors glyph rotated 90 degrees clockwise; do not add a line through it or duplicate the icon.
- Do not add glow, excessive blur, or high-brightness decoration.

## Verification checklist

- [ ] Compare implementation against the source screenshot, not a newly invented mock.
- [ ] Confirm all quick-action visual circles have the same measured diameter as the AI reference button.
- [ ] Confirm circles remain circular across supported screen sizes and densities.
- [ ] Confirm all quick-action controls are wired to the actual repository feature/command, or explicitly marked as not yet implemented.
- [ ] Confirm no unrelated editor region changed.


## Source-verified quick-action semantics

Verified against `mobile/pages/10-editor.html` and the `E.circles` click handler in `mobile/assets/editor.js`:

| Order | Source action | Actual behavior |
|---:|---|---|
| 1 | `import` | Open the add-media sheet (video / audio / image) |
| 2 | `home` | Leave the current project and return to the project list |
| 3 | `step-prev` | Single tap steps backward by segment; double tap jumps to project start |
| 4 | `marker` | Add a time marker at the current playhead; long press opens the marker list |
| 5 | `render` | Toggle preview-cache rendering and show render progress |
| 6 | `keyframes` | Open the current clip's keyframe sheet |
| 7 | `guides` | Toggle the preview composition guide lines (thirds grid) |
| 8 | `images` | Open image/background management |
| 9 | `ai` | Open the AI editing sheet (AI-assisted editing / “仿剪”) |
| 10 | `undo` | Invoke engine undo |
| 11 | `redo` | Invoke engine redo |

The shortcut immediately before the marker is **segment-back navigation**, not a generic jump button. The marker icon is a timeline marker; long-press opens its list. The keyframe icon is distinct from the curve tool in the lower editing toolbar.

## Current native implementation boundary

The native quick-action strip now renders all eleven controls in the verified source order, with a fixed **30dp × 30dp circular visual diameter** for every control (including AI). Undo/redo are wired to native callbacks. Of the other nine controls, previous-segment navigation, marker add/list, preview prewarm, keyframes, and guide toggling are handled in the native screen. Media import, return-home, image/background management, and AI editing deliberately restore the retained WebView editor and dispatch the matching legacy action.


## Bottom toolbar source inventory

The first-level category list in `mobile/assets/editor.js` is the authoritative 13-category inventory:

`剪辑、模板、音频、文字、画中画、特效、转场、滤镜、调节、比例、背景、蒙版、更多`.

The native toolbar now exposes these same 13 first-level categories in that order. Existing native-only controls (such as animation/keyframe, transform parameters, and native effect panels) remain reachable as additional second-level entries rather than being removed when the legacy feature taxonomy is restored.

All 61 repository-defined L2 entries now have a native Compose route. Existing immediate native commands and specialized panels remain preferred when their callbacks are available. Otherwise, the L2 entry opens a native presentation-only L3 panel rather than switching to the WebView merely to display the panel. Presentation-only controls remain disabled until the separate real-interaction/state phase connects each control to its authoritative host/engine command. This is UI coverage, not a claim that the corresponding feature is operational.


## Typed native quick-action callback contract

The native editor now exposes `NativeQuickAction` values for the nine non-history shortcut controls: `IMPORT_MEDIA`, `RETURN_HOME`, `STEP_PREVIOUS`, `ADD_MARKER`, `PREVIEW_RENDER`, `KEYFRAMES`, `TOGGLE_GUIDES`, `IMAGES`, and `AI_EDIT`.

`NativeEditorScreen` accepts an optional `onQuickAction` callback. The Activity pilot supplies this callback and routes the remaining legacy-only actions through an explicit enum-to-allowlist mapping. Undo and redo continue to use their dedicated native callbacks.

The callback contract is now consumed by the debug-only Activity pilot. Legacy-only actions remain explicitly delegated; the presence of a native button is not a claim that its full native engine implementation exists.


## Native toolbar parity correction

The native toolbar's second-level labels and order have been reconciled against the exact `L2` object in `mobile/assets/editor.js`, not a manually expanded list. The native toolbar now uses the repository-defined source labels for all 13 categories. Native-only panel identifiers are internal routing targets only and are not injected as extra legacy-visible actions.

A shadowed transition-routing branch was also removed so the source-defined `转场 → 预设转场` item can reach the native transition panel when its required callbacks are present. Other unavailable callbacks continue to route to the retained legacy editor.


## Runtime integration acceptance gate (pilot wired; acceptance pending)

The S5 native editor now has a real, debug-only runtime mount path:
- The existing `MainActivity` remains the launcher/formal Activity entry.
- An explicit Debug-only Intent extra and the `nativeEditor=1` route flag are both required.
- The active draft is loaded by `Engine.boot()` before the native mount request. The Android bridge restricts draft paths to app-private `.nclip` files and rejects invalid or oversized files.
- `MainActivity` validates the active engine snapshot, mounts `NativeEditorHost` in a `ComposeView`, and reuses the same `NativeEngineBridge` and `PreviewSurfaceView`.
- The existing WebView remains attached underneath the Compose host and its timers are paused while the native host owns the engine. Android Back or the native legacy-return action restores the same WebView session and preview Surface.
- The native host receives asset-ID-to-URI resolution from the same engine snapshot. Content URI read access is checked when a native feature requests the asset; unsupported schemes and inaccessible files are not passed to Android media decoders.

This is a runtime pilot, not a completed native migration. Quick actions outside the L2 panel layer still use the retained WebView fallback where their native callbacks are absent. L2 panels without native callbacks now have native presentation-only surfaces, but their controls are not yet operational. Full synchronized A/V playback, media import, export/share, and AI model/session readiness are not yet accepted as native functionality. Do not change the formal Activity entry or remove the WebView fallback.

Acceptance remains gated on the current-head Android Kotlin compile/unit tests, NDK and host CI, plus real-device verification of initial Surface attach, surface recreation during host switching, rotation/recreation, Android Back, repeated native↔legacy switching, media URI permission loss, and preservation of the active draft and edit state. Until these pass, the route must remain opt-in and must not be described as production-ready.

## Touch-target geometry follow-up (2026-11-27)

The shortcut visual circle remains **30dp × 30dp** for all eleven actions, including AI. Each visual circle is centered inside an independent **48dp × 48dp** clickable target. The larger hit target must not change the visible circle diameter; horizontal scrolling handles the resulting strip width. This separates visual parity from Android touch accessibility.


## Native layout implementation update (2026-11-28)

The current S5 native editor now follows the reference's major vertical regions:
- compact top row with share and export grouped at the right;
- centered 9:16 preview frame with a separate circular expand affordance at the lower-right of the preview stage;
- eleven quick actions in the established order, each using a 30dp visual circle inside a 48dp touch target;
- fixed-height timeline region with a 27dp ruler, 4dp major ticks, and 3dp minor ticks;
- centered three-action transport row (scissors, play/pause, delete);
- horizontally scrollable first-level toolbar and same-row second-level expansion.

The corresponding geometry is centralized in `mobile/native/android/NativeEditorLayoutSpec.kt` and guarded by `NativeEditorLayoutSpecTest`. The preview expand control is 36dp; the major region heights are 40dp (top row), 46dp (quick actions), 282dp (timeline), 56dp (transport), and 104dp (bottom toolbar), matching the 692x1536 reference's vertical proportions. These are reference-layout baselines, not permission to resize unrelated regions to make room for more controls.

The transport row uses the existing `onSplitClip` and `onDeleteClip` command callbacks when a clip is selected. Playback, share, export, and preview expansion expose typed optional callbacks; the current Activity pilot does not supply these yet, so those actions explicitly return to the retained WebView editor.

- The native first-level category toolbar now uses vector assets converted from the repository's existing `mobile/assets/icons.js` icon sprite, rather than rendering the first character of each category name. Share, fullscreen, scissors, play/pause, and delete also use the matching existing icon artwork. The scissors vector is rotated clockwise by 90 degrees and remains a single scissors glyph.
- The quick-action strip now reuses the existing icon sprite for add, home, segment-back, marker, keyframes, guides, image/background, undo, and redo; the reference's compact “渲染” and “AI” text treatments are retained. The AI circle keeps the same 30dp diameter as every other action and uses the reference-style restrained purple-to-blue fill.

The native timeline's time origin is now centered, matching the reference and the original editor's `t2x()` mapping. Initial zoom fits the visible sequence around the centered playhead; ruler intervals adapt to pixel density (56px major-tick spacing), and labels switch between seconds, sub-second precision, and `MM:SS` for longer timelines. The fixed start badge seeks to zero. Track clips render across the full timeline width while the eye, speaker, and lock controls float in a 40dp overlay rather than reserving a 120dp label gutter.

## Track-control state and feather behavior

The fixed 40dp track-control overlay contains, from left to right, visibility (eye), audio (speaker), and lock. Preserve the reference icon centers and compact spacing. The clip lane continues underneath it; do not reserve a blank gutter or move the clip origin.

A per-track horizontal blur feather is composited over the clip lane before the controls:
- On Android 12 / API 31+, draw a clipped copy of the lane and clip content with a 3dp Gaussian `RenderEffect`, then apply a horizontal `DST_IN` alpha mask.
- The mask starts at 88% opacity at the far-left edge and decreases smoothly to 0% at the right edge of the 40dp control overlay. The blur is strongest at the left and fades away toward the timeline body.
- On Android 7–11 / API 24–30, where `RenderEffect` is unavailable, retain the same horizontal alpha feather as a compatibility fallback; do not claim that these versions apply Gaussian blur.
- The eye, speaker, and lock glyphs are redrawn above the feather at full clarity. The feather must never tint, blur, or reduce their contrast.
- Recompute the effect for each row so alternating lane backgrounds remain correct. The feather is screen-space anchored and does not move independently of the fixed controls when the timeline scrolls or zooms.
- Preserve the compact 40dp visual/control region. The Canvas view also exposes TalkBack custom actions for visibility, mute, and lock on the selected track; do not widen the overlay or shift clip content to simulate larger targets.

Toggle-state colors (callback availability must not be confused with the actual toggle state):
| Control | State | Icon |
|---|---|---|
| Eye | Visible | #E4E8EA |
| Eye | Hidden | #687177 |
| Speaker | Sound on | #E4E8EA |
| Speaker | Muted | #D69A58 |
| Lock | Unlocked | #9AA3A8 |
| Lock | Locked | #D69A58 |

The glyph also changes with state (eye/eye-off, speaker/speaker-off, unlock/lock). Keep the amber restrained; do not add glow or animated flashing. A state change should update only the affected track row and must not shift timeline geometry.

## Activity runtime pilot boundary

The native editor is mounted by the existing `MainActivity` only when both conditions are true:
1. The app is a debug build (`BuildConfig.DEBUG`).
2. The Activity is explicitly launched with `com.nairoclip.app.extra.ENABLE_NATIVE_EDITOR=true`.

With that opt-in enabled, the home page adds `nativeEditor=1` to the editor route. After the legacy editor has booted and loaded its current engine snapshot, it calls the `NCNativeEditor` bridge. The Activity accepts that call only while the local `10-editor.html` document is active, validates the current engine response envelope and `result.project`, then mounts `NativeEditorHost` in a full-screen `ComposeView`.

When the home page opens an existing draft, `Engine.boot()` now consumes the `project` query parameter before reading the editor snapshot. Android's `NativeEngineBridge.loadProject()` accepts only a single `.nclip` filename under the app-private files directory, rejects traversal/out-of-root paths and files larger than 64 MB, and calls the existing `nc_project_load` C ABI on the same engine handle. If the platform cannot load the requested file, editor boot fails explicitly rather than silently showing a blank project.

The pilot reuses the Activity's existing `NativeEngineBridge` and moves the same `PreviewSurfaceView` into the Compose host. It does not create a second engine or renderer Surface. The WebView remains attached and alive underneath the overlay, but `WebView.onPause()` is called while the native host owns the shared engine so the hidden page does not continue polling/rendering concurrently. The native host's legacy-return action and Android Back remove the overlay, restore the same preview Surface to the original root, call `WebView.onResume()`, and reveal the existing WebView editor. A resize event asks the WebView to recalculate the legacy preview rectangle.

This is an internal validation route, not the formal application route:
- The launcher intent filter remains on `MainActivity`.
- The extra is ignored by release builds.
- No Activity entrypoint is replaced and no WebView fallback is removed.
- ADB launch for a debug APK: `adb shell am start -n com.nairoclip.app/.MainActivity --ez com.nairoclip.app.extra.ENABLE_NATIVE_EDITOR true`.

Acceptance still requires Android Kotlin compilation/unit tests, NDK and host CI, plus real-device checks for Surface attach/detach, rotation/recreation, system Back, repeated native↔legacy switching, and preservation of the current project state. Until those pass, the pilot must remain opt-in.

## Native host boundary

`NativeEditorHost` and `NativeEditorHostController` provide a feature-scoped host without changing `MainActivity` or the formal WebView entry. The host serializes engine mutations and reads back authoritative timeline/history state. Native clip split/delete/duplicate/ripple-delete, undo/redo, track visibility/mute/lock, markers, transforms/keyframes, speed/speed curves, clip audio/denoise, filters/LUT/color grade/masks, effects, transitions, text clips and subtitle cues are wired through the command adapter. Scrub requests render through `NativePreviewSurfaceController` on its dedicated worker, including a render request when the Surface attaches.

For automatic subtitles, the timeline snapshot now retains each clip's `assetId`. The host accepts an asset-ID-to-`content://` URI resolver, a loaded `NativeSpeechSessionWorker`, and its model-ready state; it maps the selected clip through `NativeSpeechSourceRange` and connects the existing `NativeAutoSubtitleCoordinator` to the native panel. The host takes ownership of a supplied speech worker and closes it when disposed. The model loader/asset repository must supply the worker and URI resolver; this does not change Activity routing.

Full synchronized A/V playback, export/share, media import and AI entry points still use the retained WebView fallback. They are not represented as completed native functions. The host is mounted only through the debug-only, intent-gated pilot; it is not the formal Activity entry.

## Full-page native migration execution record (2026-12-02)

The user has explicitly assigned the complete editor-page migration to the timeline-development workstream as well. This supersedes any narrower interpretation that this workstream owns only the timeline widget.

### Immutable visual source

- Canonical image: ChatGPT Library `/NairoClip/Design References/Editor UI Reference 2026-11-27.png`.
- Dimensions: 692 × 1536 px.
- The image is a complete page reference, not a suggestion or a generic inspiration image. It must remain immutable.
- The repository copy of this specification is not a substitute for comparing the implementation with the actual PNG.

### Page scope

The native page includes the top share/export row, centered 9:16 preview and circular expand affordance, eleven circular quick actions, timeline ruler/readout/playhead/tracks, three transport actions, all thirteen first-level tool categories, their second-level actions, and their associated editing panels.

The screenshot governs visual composition. The existing repository's feature definitions, business behavior, engine commands, and JNI/C ABI contracts govern feature completeness. The only permitted layout planning area is the bottom category toolbar, which may scroll horizontally to expose the full existing feature inventory. No other screenshot region may be resized, repositioned, restyled, replaced, added to, or removed.

### Verified starting point

- `NativeEditorScreen.kt` already contains Compose implementations for the top bar, preview stage, quick-action strip, timeline, transport row, toolbars, and multiple editing panels.
- `NativeTimelineView.kt` is a dedicated native Android View for drawing and manipulating the timeline.
- `NativeEditorHost.kt` and `NativeEditorHostController.kt` connect a number of timeline, history, transform, keyframe, speed, audio, effects, filters, masks, transitions, text, and subtitle operations to the existing engine.
- The current runtime mount is still an opt-in debug pilot. The formal Activity entry still launches the WebView editor.
- The current host still delegates some actions to the legacy editor. Specifically, share/export/preview expansion are legacy callbacks; return-home and AI entry are legacy-routed; second-level actions without completed native UI/command routes still fall back. Full synchronized audio/video playback is not yet accepted as native.

These are partial foundations, not acceptance of a complete native editor.

### Legacy UI removal gate

The old editor presentation must be removed from the repository only after its complete user-visible feature set and interactions have native replacements and the replacements are verified. The removal pass must:

1. Separate DOM/rendering-only code from business behavior in the legacy editor.
2. Port every still-used operation, validation rule, state transition, and command mapping into native Kotlin/Compose host code or the existing engine interfaces.
3. Keep all useful JNI, C ABI, C++ engine, data-model, persistence, import/export, and business-logic contracts.
4. Search all repository references and build/resource-generation paths before deleting obsolete HTML/CSS/JS presentation files and unused UI-only assets.
5. Run the applicable host, Android, and NDK tests and verify the native editor on supported device/window sizes.
6. Remove the obsolete editor UI implementation from the repository itself, not merely hide it, move it to another branch, or leave it as the production screen.

Do not delete legacy presentation files while a native action still depends on them. Do not delete useful interfaces or engine logic as part of UI cleanup. Do not merge PR #32 as part of this work.

### Initial native feature-port batch (2026-12-02)

- Added project canvas width/height to the strict native timeline snapshot, sourced from the existing JNI `BuildState()` fields.
- Added a native canvas-size adapter using the existing `nc_canvas_set_ex` C ABI, with range checks, the existing Preserve adaptation mode, bridge-lock serialization, and authoritative editor-state readback.
- Connected the adapter through `NativeEditorHostController` and `NativeEditorHost`.
- Migrated the six fixed canvas-ratio choices and custom width/height entry under the existing `比例` L2 toolbar. Preset dimensions match the legacy editor's 1080px reference-width rounding. Custom dimensions retain the legacy 16–8192 bounds.
- Routed `背景 → 颜色` to the existing native image/background panel; blur/style/fill remain pending until their exact legacy semantics and engine contracts are ported.
- Added unit coverage for ratio dimensions, custom bounds, and required canvas dimensions in engine snapshots.
- These source changes have been pushed to `work/native-editor-full-page-1to1`. The S5 validation workflow was extended to accept pushes to this dedicated branch family, but no workflow run has yet been returned for the latest commit. Android compilation and tests are therefore **not yet verified**.


## Native L3 presentation coverage update (2026-12-03)

- `NativeEditorFeaturePanelCatalog` mirrors all 13 L1 categories and all 61 L2 entries in `NativeEditorToolbarSpec`; a unit test asserts complete L2 presentation coverage.
- The native L3 presentation layer includes single-page parameter groups, dual-page/curve layouts, preset grids, sliders, switches, segmented controls, color swatches, numeric fields, text-input presentation, action rows, and truthful empty states for engine-provided template lists.
- Effect, filter, and transition grids reuse the repository's packaged `mobile/static/grid` preview assets. Music and sound-effect rows reuse their existing static preview images. Mask preset cells use outline-only vector glyphs rather than photo thumbnails.
- This update does not claim real command wiring, persistent control state, or full responsive acceptance. Those remain the next phase after native UI presentation coverage is complete.
