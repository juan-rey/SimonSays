# SimonSays — SSButton Custom Button Control — Specification

| | |
|---|---|
| **Spec ID** | BTN-SPEC |
| **Status** | Active — reverse-engineered from shipping source (v0.7); smart text layout + centered icon option added 2026-07-10; PNG/JPG icon support added 2026-07-11; label length clamped (BTN-F46) 2026-09-25; paste chords forwarded (BTN-F71) 2026-10-09; display text (BTN-F47) 2026-10-11; top/bottom icon auto-size capped by the label line (BTN-F30) 2026-10-16; gaze hover (BTN-F66) 2026-10-24; resting-cursor guard for armed dialog buttons (BTN-F75) 2026-11-02; per-button dwell repeat, second stage and dwell time added 2026-11-16 (BTN-F82); icon kept `iconPadding` inside the border (BTN-F30) 2026-11-19; subclass hooks (BTN-F83) and the `SSCheckbox` checkbox (BTN-F84 to BTN-F88) 2026-11-22; the `SSRadioButton` radio button (BTN-F89 to BTN-F93) 2026-11-22; a framed look with `BS_PUSHLIKE` (BTN-F94) 2026-11-22; a dwell kept within the tolerance radius around the button (BTN-F63) 2026-11-25; that margin has its own value, no longer the tolerance radius (BTN-F63) 2026-11-27; a move carries the dwell state (BTN-F03) 2026-11-27; a click that leaves activation and focus alone (BTN-F95) 2026-12-05; a finger or pen held on a repeat or second-stage button as the left mouse button (BTN-F96) 2026-12-09; a converted dialog button's label without Windows' shortcut markers (BTN-F75) 2026-12-17; no highlight left over when a button's window is made again (BTN-F97) 2026-12-25 |
| **Version** | 1.23 (2026-12-25) |
| **REQ prefix** | `BTN-F##` (functional), `BTN-N##` (non-functional) |
| **Applies to** | SimonSays – Simply Speak (Win32 C++ desktop AAC app) |
| **Source of truth (code)** | [`include/SSButton.h`](../../include/SSButton.h), [`src/SSButton.cpp`](../../src/SSButton.cpp) |
| **Master spec** | [`docs/spec.md`](../spec.md) |

---

## Contents
- [0. How to use this spec](#0-how-to-use-this-spec)
- [1. Overview](#1-overview)
- [2. Background & context](#2-background--context)
- [3. Goals & non-goals](#3-goals--non-goals)
- [4. Glossary](#4-glossary)
- [5. Personas & scenarios](#5-personas--scenarios)
- [6. Requirements (EARS)](#6-requirements-ears)
- [7. Architecture & components](#7-architecture--components)
- [8. Detailed design](#8-detailed-design)
- [9. Data model & persistence](#9-data-model--persistence)
- [10. Key interfaces](#10-key-interfaces)
- [11. UI specification (visual anatomy)](#11-ui-specification-visual-anatomy)
- [12. Configuration & tuning constants (single source of each)](#12-configuration--tuning-constants-single-source-of-each)
- [13. Diagnostics](#13-diagnostics)
- [14. Edge cases & error handling](#14-edge-cases--error-handling)
- [15. Acceptance criteria (testable)](#15-acceptance-criteria-testable)
- [16. Implementation status matrix](#16-implementation-status-matrix)
- [17. Known limitations & provisional items](#17-known-limitations--provisional-items)
- [18. Future work / out of scope](#18-future-work--out-of-scope)
- [19. Open questions](#19-open-questions)
- [20. Build & run](#20-build--run)

---

## 0. How to use this spec

See [`AGENTS.md`](../../AGENTS.md) and [`docs/spec.md`](../spec.md) §2 for the shared
working agreement, EARS phrasing, ID scheme, status tags, and acceptance-criteria
/ status-matrix formats. This file is the source of truth for the **`SSButton`
owner-drawn custom button control** — the reusable widget every clickable surface
in SimonSays is built from. Reference format: [`docs/specs/dwell.spec.md`](dwell.spec.md).

This spec was written **from the existing code**. Correct a fact here that no
longer matches [`src/SSButton.cpp`](../../src/SSButton.cpp); where a
requirement and the code differ, follow [`AGENTS.md`](../../AGENTS.md) §4.

> **Boundary with DWELL-SPEC.** `SSButton` *hosts* the gaze dwell-click feature,
> but the dwell-click behavior, timing, mode resolution, and detection are owned
> by [`docs/specs/dwell.spec.md`](dwell.spec.md) (§6.1/§6.2/§7.4). This spec
> documents the **button surface** the dwell feature plugs into and does **not**
> restate or renumber the dwell requirements; see §6.9.

---

## 1. Overview

`SSButton` is a self-contained, owner-drawn Win32 push-button control wrapping an
`HWND` of a custom registered window class (`"SSButton"`). It replaces the stock
`BUTTON` to give SimonSays full control over appearance (flat / 3D-beveled /
rounded surfaces, custom colors, color-emoji and `.ico`/`.png`/`.jpg` icons,
multi-line and RTL-aware text) while preserving standard button semantics — it fires
`WM_COMMAND` / `BN_CLICKED` to its parent exactly like a real button, supports
mouse, keyboard (Space/Enter), and focus interaction, and integrates with the
dialog manager.

It is also the activation surface for **gaze dwell-click** (§6.9): every
`SSButton` can be triggered by holding the tracking point on it, with an inline
progress bar, driven by the shared `SSDwellConfig` and `GazeProviderChain`.

---

## 2. Background & context

SimonSays renders dense grids of category/phrase buttons plus dialog buttons and
calibration probes, and must theme them consistently (custom palettes, emoji
icons, rounded corners) across light/dark system themes, multiple monitors, RTL
languages, and an experimental gaze workflow. The stock `BUTTON` control cannot
deliver color-emoji glyphs, the bespoke bevel/rounded styling, per-instance dwell
opt-out, or the activation-source tracking the dwell calibration needs — hence a
custom owner-drawn control.

The control is intentionally **dependency-light**: for dwell it touches only
`SSDwellConfig` and `GazeProviderChain` (never concrete gaze providers or the
detector), per the layering rules in [`dwell.spec.md`](dwell.spec.md) §7.4.

---

## 3. Goals & non-goals

**Goals**
- A reusable owner-drawn button with consistent custom theming and standard
  `BN_CLICKED` semantics.
- Color-emoji and file-based icon (`.ico`, `.png`, `.jpg`) support with flexible
  placement and auto-sizing.
- Flicker-free rendering; correct behavior across themes, DPI-unaware
  multi-monitor layouts, and RTL.
- Host the gaze dwell-click feature without depending on its internals.
- Movable, non-copyable value type with clean resource ownership.

**Non-goals**
- The dwell-click behavior/timing/detection itself — owned by
  [`dwell.spec.md`](dwell.spec.md).
- Layout/placement of buttons within host windows (owned by the host:
  `CategoryWindow`, `MainWindow`, dialogs).
- Per-monitor-v2 DPI awareness (the process is DPI-unaware; see §17).

---

## 4. Glossary

| Term | Meaning |
|---|---|
| **SSButton** | The custom owner-drawn button control (HWND of class `"SSButton"`). |
| **SSButtonConfig** | The configuration bundle (background, text, border, icon) applied to a button. |
| **Bevel** | The raised/sunken 3D border drawn from derived highlight/shadow colors. |
| **Staging surface** | The process-wide D2D DC-render-target + DIB used to composite color emoji. |
| **Activation source** | How the last `BN_CLICKED` was produced: None / Mouse / Keyboard / Dwell. |
| **Host** | The parent window that owns/places SSButtons and receives their `BN_CLICKED`. |

---

## 5. Personas & scenarios

- **H1 — Category/phrase grid (`CategoryWindow`)**: many SSButtons with emoji
  icons and custom colors; F-keys must reach the host for hotkeys; gaze dwell
  activates them.
- **H2 — Dialog buttons (Settings, Dwell window, Edit)**: OK/Cancel and probes;
  Tab navigation, Space/Enter activation, focus ring.
- **H3 — Dwell calibration probes (Dwell window)**: one dwell-enabled, one
  dwell-disabled SSButton; the host reads `GetLastActivation()` to distinguish a
  gaze dwell from a physical click (see [`dwell.spec.md`](dwell.spec.md) §6.5).

---

## 6. Requirements (EARS)

Status tags per [`docs/spec.md`](../spec.md) §2.3. All requirements below are
implemented in the current source; tags reflect that, with `[Done*]` where
correctness depends on an environment assumption.

### 6.1 Window class & instance lifecycle

- **BTN-F01 [Done]** THE SYSTEM SHALL register a process-wide `WNDCLASSEX` named
  `"SSButton"` (`CS_HREDRAW|CS_VREDRAW|CS_DBLCLKS`, no class background brush)
  exactly once, treating `ERROR_CLASS_ALREADY_EXISTS` as success.
- **BTN-F02 [Done]** WHEN `Create()` is called THE SYSTEM SHALL create a
  `WS_CHILD` window of the `"SSButton"` class with the supplied id/text/rect/
  styles/config and store the instance pointer in `GWLP_USERDATA` (set on
  `WM_CREATE`).
- **BTN-F03 [Done]** THE SSButton SHALL be **movable but non-copyable**; on move
  THE SYSTEM SHALL re-point `GWLP_USERDATA` to the new instance address, carry
  the button's whole state to it, a dwell in progress included (its clock,
  pause, LeaveGrace and fire generation, [`dwell.spec.md`](dwell.spec.md)
  REQ-F15, REQ-F111), and leave the moved-from object unable to destroy the
  `HWND`. *(2026-11-27: five dwell fields were not moved, the last-point tick
  since the blink gap and four since 2026-11-25; a button moved mid-dwell
  lost its pause and, once any dwell had fired, was cancelled. No SimonSays
  path moves a button mid-dwell; verified by inspection and build.)*
- **BTN-F04 [Done]** WHEN an SSButton is destroyed (or `Destroy()` is called) THE
  SYSTEM SHALL destroy the owned `HWND` if valid and release the loaded icon; on
  `WM_DESTROY` it SHALL cancel any running dwell timer **while the HWND is still
  valid** and clear the cached handle.
- **BTN-F05 [Done]** THE SYSTEM SHALL provide a static `ReleaseSharedResources()`
  that frees the process-wide D2D factory, DWrite factory, WIC factory, cached
  text format, and emoji staging surfaces, to be called once after the last
  button is destroyed.

### 6.2 Configuration & appearance model

- **BTN-F10 [Done]** THE SYSTEM SHALL accept an `SSButtonConfig` (background type/
  color, text color type/color, border style/corner-radius/width, icon type/
  position/emoji/path/size/padding) with safe defaults, applied via `SetConfig()`
  with a repaint.
- **BTN-F11 [Done]** WHEN `SetConfig()` changes the icon file path, THE SYSTEM
  SHALL release the previously loaded icon and, for `StandardIcon`, load the file
  routed by extension: `.png`/`.jpg`/`.jpeg` (case-insensitive) → WIC decode into
  a premultiplied 32-bpp DIB (`m_hImage`, see BTN-F13); anything else → `.ico`
  via `LoadImage` at the configured size (or `SSBUTTON_ICON_DEFAULT_SIZE`) into
  an `HICON`. WHEN the icon type changes away from `StandardIcon` it SHALL
  release the loaded handle(s) even if the path is unchanged. The load happens
  **once** per path change (`SetConfig`/`SetIcon`), never per paint.
- **BTN-F12 [Done]** THE SYSTEM SHALL clamp `borderWidth` to `[0, 2]`.
- **BTN-F13 [Done]** WHEN loading a `.png`/`.jpg` icon THE SYSTEM SHALL first
  read the image dimensions from the header (`IWICBitmapFrameDecode::GetSize`,
  no pixel decode), and IF the longest side exceeds the decode cap (module
  variable, default `SSBUTTON_ICON_MAX_DECODE_SIZE` = 256) THEN it SHALL attach
  an `IWICBitmapScaler` (Fant) so the image is downscaled **during decode** to
  the cap on its longest side, aspect preserved (a cap, not a target: smaller
  images are not upscaled) — bounding memory per icon and preventing a
  decompression bomb from ever materializing at full resolution.
- **BTN-F14 [Done]** THE SYSTEM SHALL validate every `HRESULT` in the WIC decode
  chain; IF the file is missing, corrupt, or otherwise undecodable THEN the
  button SHALL degrade to **no icon** (null handle) with no exception and no
  crash.

### 6.3 Rendering (owner-draw)

- **BTN-F20 [Done]** WHILE handling `WM_PAINT` THE SYSTEM SHALL render the whole
  control into an off-screen buffer and blit it (double-buffered), and SHALL
  suppress background erase (`WM_ERASEBKGND` returns non-zero).
- **BTN-F21 [Done]** THE SYSTEM SHALL fill the surface with the state-resolved
  background color: `Square` via `FillRect`; `Rounded` via `RoundRect` over a
  buffer first seeded with the **parent's** background (so rounded corners show
  the parent through instead of black).
- **BTN-F22 [Done]** THE background color SHALL resolve by state in priority
  order: disabled → disabled color; pressed → pressed color; hovered (by the
  mouse **or** by gaze, BTN-F66) **or** focused → hover color; otherwise base
  background.
- **BTN-F23 [Done]** WHEN `borderWidth > 0` THE SYSTEM SHALL draw a raised
  (unpressed) or sunken (pressed) bevel from the derived highlight/light/shadow/
  dark-shadow colors, in `Square` or `Rounded` geometry; a `BS_FLAT` button SHALL
  draw a single flat dark outline.
- **BTN-F24 [Done]** THE content area SHALL be inset by `borderWidth`; WHEN
  pressed and not `Rounded` THE SYSTEM SHALL offset content by `(1,1)`.
- **BTN-F25 [Done]** WHILE focused and enabled THE SYSTEM SHALL draw a dotted
  (`PS_DOT`) focus outline just outside the border (`Square` or `Rounded`), using
  the resolved text color as the pen.

### 6.4 Icons & emoji

- **BTN-F30 [Done]** THE SYSTEM SHALL place the icon/emoji at the configured edge
  (`Left`/`Right`/`Top`/`Bottom`) and shrink the label area accordingly. WHEN
  `iconSize == 0` it SHALL auto-size the icon: at `Left`/`Right` from the
  content height; at `Top`/`Bottom` from `min(content width, content height −
  one line of label)` — the line being the label font's `tmHeight`, nothing
  reserved when the label is empty — so a wide key cannot grow the icon over
  its text; in every case minus `2 × (iconPadding + borderWidth)`. THE icon
  SHALL sit `iconPadding` px inside the content area on its own edge, and the
  label SHALL start `iconPadding` px beyond the icon. *(Amended
  2026-10-16: `Top`/`Bottom` used the content width alone, so wide keys —
  Morse and Spelling letters — drew a huge icon that squeezed the label.
  Amended 2026-11-19: the icon touched the border on its own edge, and
  `iconPadding` was only the gap to the label, although `SSButton.h`
  documented it as the space to the border too; a fixed-size icon in a tall
  button looked pushed against its edge — developer report from SimonSays
  Gaze.)* WHEN the position is `Center` THE SYSTEM SHALL center the icon in
  the whole content area (no band carved; auto-size from `min(width, height)`);
  while an icon is present it SHALL **suppress the label** under smart layout
  (icon-only), but IF an explicit `BS_*` alignment is set (a non-smart
  `text-layout`) THEN it SHALL draw the label at that alignment over the
  centered icon.
- **BTN-F31 [Done]** THE SYSTEM SHALL draw a `StandardIcon` as follows: an
  `HICON` (`.ico`) centered in its area via `DrawIconEx` (stretched to the
  square icon size); a WIC-decoded image (`.png`/`.jpg`) via `AlphaBlend`
  (`AC_SRC_OVER`/`AC_SRC_ALPHA`, premultiplied) **aspect-fit** into the square
  icon box and centered — the pre-decoded DIB is scaled in the blit, so resizing
  the button never re-decodes the file.
- **BTN-F32 [Done*]** THE SYSTEM SHALL render an `Emoji` with Segoe UI Emoji
  **color** glyphs through a Direct2D `ID2D1Factory1` DC render target
  (`PREMULTIPLIED` alpha, `GRAYSCALE` AA) over a top-down 32-bpp DIB, composited
  to the target via `AlphaBlend`, using `ID2D1DeviceContext::DrawText` with
  `ENABLE_COLOR_FONT`. *Color output requires `ID2D1Factory1` + Windows 8.1+;
  see BTN-F33 fallback.*
- **BTN-F33 [Done]** IF the device-context color path is unavailable (pre-8.1)
  THEN THE SYSTEM SHALL draw the emoji **monochrome**; WHILE the button is
  disabled THE emoji SHALL be drawn grey.
- **BTN-F34 [Done*]** THE emoji render target SHALL be created at **96 DPI**
  (DIPs == pixels) and its staging surfaces cached process-wide by pixel size,
  recreated on `D2DERR_RECREATE_TARGET`. *Correctness of px==DIP relies on the
  process being DPI-unaware (see [`dwell.spec.md`](dwell.spec.md) REQ-F72, §17).*

### 6.5 Text & font

- **BTN-F40 [Done]** THE SYSTEM SHALL draw the label honoring `BS_LEFT`/
  `BS_RIGHT`/`BS_CENTER` horizontally and `BS_TOP`/`BS_BOTTOM`/`BS_VCENTER`
  vertically; an axis with **no** explicit bit is centered (BTN-F45).
- **BTN-F41 [Done]** WHEN `BS_MULTILINE` is set THE SYSTEM SHALL word-wrap the
  label (`DT_WORDBREAK`) and vertically position the wrapped block (top/bottom/
  center per the resolved vertical alignment) using a `DT_CALCRECT` measure pass.
- **BTN-F45 [Done]** FOR a text axis with **no** explicit `BS_*` bit THE SYSTEM
  SHALL center the label on that axis. Because the label is drawn in the content
  rect **after the icon area has been carved out**, this centers the label
  within the space left over by the icon (icon `Top`→caption centered in the
  band below it, `Left`→text centered in the band beside it, …), or within the
  whole interior when there is no icon. This centered placement is the built-in
  default ("smart" layout); an explicit `BS_*` bit pins the label to that edge
  of the leftover area instead.
- **BTN-F42 [Done]** WHILE disabled THE label SHALL render in `COLOR_GRAYTEXT`.
- **BTN-F43 [Done]** `SetText()` / `WM_SETTEXT` SHALL keep the cached label
  string in sync with the window text; a null text pointer SHALL be treated as
  empty.
- **BTN-F44 [Done]** THE SYSTEM SHALL render with the font supplied via
  `SetFont()` / `WM_SETFONT` (**not owned**) and return it on `WM_GETFONT`.
- **BTN-F46 [Done]** THE SYSTEM SHALL clamp every label it hands to USER32 —
  `Create()`, `SetText()` and `WM_SETTEXT` — to `SSBUTTON_MAX_TEXT_LENGTH`
  (1024 characters), appending a horizontal ellipsis (U+2026) when it truncates.
  The clamp is **cosmetic**: a button label is a display artifact, no caller
  reads it back as data, and the owning model keeps the full text.

  > *Why (2026-09-25).* USER32 stores window text with a 16-bit length, and both
  > failure modes are silent:
  > `CreateWindowEx` returns **NULL** above 65,535 characters (measured: 65,535
  > succeeds, 65,536 fails), and `SetWindowText` past the same limit returns
  > **TRUE while storing nothing**, leaving the label empty. A 90,297-character
  > phrase pasted into a board therefore produced **no button at all** — the
  > phrase saved to the registry, loaded, and exported correctly, but was
  > invisible and unselectable, which is indistinguishable from data loss until
  > you export and read the file. Clamping in `SSButton` rather than at the call
  > sites covers category names and phrase labels alike, and bounds the
  > `DT_WORDBREAK` measure pass (BTN-F41) that otherwise ran over the whole
  > string on every paint.
- **BTN-F47 [Done]** WHEN a **display text** is set (`SetDisplayText( text,
  font )`, font not owned, may be null) THE SYSTEM SHALL draw it — in that font
  when given, otherwise the BTN-F44 font — in place of the window text, under
  the same alignment, multiline, disabled and centered-icon rules
  (BTN-F40–F42/F45); the window text is left unchanged and stays the
  accessible name. An empty display text draws the window text again. The
  display text is clamped like the label (BTN-F46). Used by the main window's
  vertical-taskbar symbols ([`taskbar.spec.md`](taskbar.spec.md) TBR-F22).

### 6.6 Colors & theming

- **BTN-F50 [Done]** WHEN custom colors are set THE SYSTEM SHALL derive hover
  (delta +18), pressed (−25), and disabled (+20) shades, and the highlight/light/
  shadow/dark-shadow border colors via brightness factors, from the base
  background; custom text color applies only when text color type is `Custom`.
- **BTN-F51 [Done]** `SetSystemColors()` SHALL source face/text/bevel colors from
  `GetSysColor` and SHALL always cache a concrete text color (the focus pen reads
  it; `CreatePen(CLR_NONE)` would yield garbage).
- **BTN-F52 [Done]** WHEN `WM_SYSCOLORCHANGE` / `WM_THEMECHANGED` arrives and
  background type is `Default` THE SYSTEM SHALL refresh the system-derived colors
  and repaint.

### 6.7 Activation — mouse, keyboard, focus

- **BTN-F60 [Done]** ON activation THE SYSTEM SHALL post `WM_COMMAND` with
  `BN_CLICKED` to the parent, identical to a standard `BUTTON`.
- **BTN-F61 [Done]** WHEN the left mouse button is pressed THE SYSTEM SHALL
  capture the mouse, set focus (unless BTN-F95), and mark pressed; WHEN released **inside** the
  client rect while enabled it SHALL set activation source = `Mouse` and fire the
  click. (Press also cancels any dwell and starts a cooldown — see §6.9 /
  [`dwell.spec.md`](dwell.spec.md) REQ-F16.) A press held on a button set to
  repeat or to a second stage follows BTN-F67 instead. On such a button a
  finger or a pen presses and releases it the same way (BTN-F96).
- **BTN-F62 [Done]** WHEN `Space` or `Enter` is pressed and released while enabled
  THE SYSTEM SHALL set activation source = `Keyboard` and fire the click.
- **BTN-F63 [Done]** WHILE the cursor is over the button THE SYSTEM SHALL show the
  hover state and request `WM_MOUSELEAVE`; ON leave it SHALL clear hover/pressed
  (not the press of a finger or pen, BTN-F96: it is not the cursor's).
  A dwell in progress is kept for up to *LeaveGrace* off the button
  ([`dwell.spec.md`](dwell.spec.md) REQ-F15, since 2026-11-24, 150 ms by
  default; it was cancelled at once before). Within the margin of its edge
  (`SSDwellConfig::GetMarginPx`, 10 px by default; the tolerance radius
  from 2026-11-25 to 2026-11-27), and not on another dwell-enabled button,
  the point counts as on the button (since 2026-11-25); time beyond it pauses the dwell, which then goes on from where it stopped. A button held after firing ends its
  hold.
- **BTN-F64 [Done]** `WM_SETFOCUS` / `WM_KILLFOCUS` SHALL toggle the focus visual;
  kill-focus SHALL also clear pressed and key-held state.
- **BTN-F65 [Done]** THE SYSTEM SHALL expose the most recent activation source
  (`None`/`Mouse`/`Keyboard`/`Dwell`) via `GetLastActivation()`.
- **BTN-F66 [Done]** THE SYSTEM SHALL keep a **gaze-hover** state, set and
  cleared only by the static `UpdateGazeHover( hasPoint, screenPt )` /
  `ClearGazeHover()` (called by the host's gaze timer, behavior owned by
  [`dwell.spec.md`](dwell.spec.md) REQ-F103), and SHALL resolve it like mouse
  hover (BTN-F22). At most one button holds it; it is tracked by HWND, looked
  up through the owning process (BTN-N06), the window class and
  `GWLP_USERDATA` on each change, repainted
  only when it changes, and reset in `WM_DESTROY` so nothing points at a dead
  window. *(Added 2026-10-24; AC-16 Pass.)*
- **BTN-F67 [Done]** WHERE a button is set to repeat while held or to a
  second stage (`SetDwellRepeat( RepeatWhileHeld | SecondStage, ms )`,
  [`dwell.spec.md`](dwell.spec.md) REQ-F106/F107), WHILE the left mouse
  button (or a finger or a pen, BTN-F96) stays pressed on it with the
  pointer inside, THE SYSTEM SHALL fire
  the click (activation source `Mouse`) once `ms` have passed; for repeat
  while held it SHALL fire again every `ms`, each interval counted from when
  the one before was due as in REQ-F106, and for a second stage it SHALL
  then send `SSBN_DWELLSECONDSTAGE` once and stop. A release after either
  fires nothing more; a release before `ms` is the click of BTN-F61. With
  the pointer off the button the time starts again. Buttons that fire once
  are unchanged. No progress is drawn. *(Added 2026-11-21 for SimonSays
  Gaze, whose on-screen keyboard is to replace the Windows touch keyboard:
  press and hold gives a letter's variants and repeats Backspace and the
  arrows, as holding the gaze does. Its own timer, `SSBUTTON_HOLD_TIMER_ID`,
  runs only while such a press lasts. AC-24 Pass.)*
- **BTN-F95 [Done] (no-activate click)** WHERE `SetNoActivate( true )` is
  set, a mouse click SHALL NOT activate the button's top-level window or move
  the keyboard focus to the button: `WM_MOUSEACTIVATE` answers
  `MA_NOACTIVATE`, and the press skips BTN-F61's `SetFocus`. The press, the
  capture, the pressed look and the click are as in BTN-F61; keyboard and
  dwell activation are unchanged. Off by default. *(Added 2026-12-05 for
  SimonSays' input flyout: while it is open, a click on the bar's preview or
  `Play` leaves the flyout open and typed in
  ([`settings.spec.md`](settings.spec.md) SET-F62).)*
- **BTN-F96 [Done*] (touch and pen hold)** WHERE a button is set to repeat
  while held or to a second stage (BTN-F67), WHEN the first finger, or a pen
  tip without its barrel button, touches it while enabled THE SYSTEM SHALL
  press it then as BTN-F61 does (dwell cancelled and cooldown, REQ-F16; the
  pressed look; the focus unless BTN-F95), without capturing the mouse;
  WHILE it stays down BTN-F67 SHALL apply with its own position in place of
  the cursor's; and WHEN it lifts on the button THE SYSTEM SHALL fire the
  click (activation source `Mouse`, as a tap reported before) unless the
  hold fired. A lift off the button, a cancelled contact
  (`POINTER_FLAG_CANCELED`) or a lost one (`WM_POINTERCAPTURECHANGED`) fires
  nothing. The button handles that finger's or pen's `WM_POINTERDOWN`,
  `WM_POINTERUPDATE` and `WM_POINTERUP` itself, so Windows makes no click or
  right click from them. Everything else is left to Windows as before:
  buttons that fire once, the mouse, a second finger and the barrel button;
  a finger held on a button that fires once still becomes Windows' right
  click when lifted. *(Added 2026-12-09 for SimonSays Gaze's keyboard
  (KBD-F69): left to Windows, a finger or pen press arrives only on lifting
  and a held one becomes a right click (SimonSays Gaze's SPK-13). No
  SimonSays button repeats or has a second stage, so SimonSays is unchanged.
  `GetPointerType` needs Windows 8; SimonSays already needs Windows 10.
  Done* because tested with Windows' simulated touch and pen only. AC-38
  Pass.)*
- **BTN-F97 [Done] (no state left over)** WHEN a button's window is destroyed
  THE SYSTEM SHALL clear its hover, gaze-hover, pressed, focus and key-held
  states, so that a window created again from the same object starts in its
  base colour. *(Added 2026-12-25. A button highlighted when its window
  closed came back highlighted, and as it no longer asked for
  `WM_MOUSELEAVE` (BTN-F63), the mouse leaving did not clear it. Seen in
  SimonSays Gaze's action panel, which keeps its button objects; SimonSays'
  category window makes new ones each time. AC-40.)*

### 6.8 Dialog & layout integration

- **BTN-F70 [Done]** THE SYSTEM SHALL report `DLGC_BUTTON | DLGC_WANTALLKEYS`
  (and **not** `DLGC_WANTTAB`) so it receives all keys — including F-keys — while
  `Tab` still navigates between siblings.
- **BTN-F71 [Done]** WHEN a `WM_KEYDOWN` for `VK_F1`..`VK_F24` arrives THE SYSTEM
  SHALL forward it to the parent and consume it, so host F-key hotkeys (e.g.
  `CategoryWindow` F3–F10) work even when an SSButton has focus. The paste
  chords `Ctrl+V` and `Shift+Insert` are forwarded and consumed the same way
  (*amended 2026-10-09* for the Categories window's bulk paste,
  [`categories-phrases.spec.md`](categories-phrases.spec.md) CAT-F52); hosts
  that do not handle them ignore the forwarded `WM_KEYDOWN`.
- **BTN-F72 [Done]** `updateRtlExStyle()` SHALL toggle
  `WS_EX_LAYOUTRTL | WS_EX_RTLREADING` and reframe (`SWP_FRAMECHANGED`); GDI
  mirroring then renders a logical-`Left` icon/text on the visual right.
- **BTN-F73 [Done]** `SetStyle()` / `WM_STYLECHANGED` SHALL update the cached
  style/ex-style and repaint.
- **BTN-F74 [Done]** WHEN `VK_ESCAPE` arrives and the parent is a dialog
  (class `#32770`) THE SYSTEM SHALL send the parent `WM_COMMAND(IDCANCEL,
  BN_CLICKED)` with a null `lParam` and consume the key, as the dialog manager
  does for a standard button (BTN-F70 keeps it from seeing the key); otherwise
  THE SYSTEM SHALL forward the `WM_KEYDOWN` to the parent and consume it, like
  the F-keys (BTN-F71), so the Categories window hides on Esc while a phrase
  or category button has focus (before, the focused button swallowed Esc).
  Hosts that do not handle Esc ignore it. Used by the message dialog
  ([`localization.spec.md`](localization.spec.md) LOC-F32), the dwell
  window's probes and the Categories window. *(Added 2026-10-31.)*
  Likewise, WHEN `VK_TAB` arrives and the parent is a dialog THE SYSTEM SHALL
  send the parent `WM_NEXTDLGCTL` (previous control with Shift held, next
  otherwise) and consume the key, so Tab and Shift+Tab move the focus as they
  do from a standard button; outside a dialog Tab is left to the host.
  *(Added 2026-11-02: before, Tab did nothing on a focused dialog button.)*
- **BTN-F75 [Done]** `SSButton::ConvertDialogPushButtons( hDlg )` SHALL replace
  each direct child of class `Button` with style `BS_PUSHBUTTON` or
  `BS_DEFPUSHBUTTON` (not checkboxes, radios or group boxes; checkboxes have
  their own conversion, BTN-F88) by an SSButton
  with the same id, rect (mapped whole, so mirrored dialogs work), text,
  font, `WS_VISIBLE` / `WS_TABSTOP` / `WS_GROUP` / `WS_DISABLED`, RTL ex-styles
  and z-order (inserted right after the original, which is then destroyed),
  with the default square border (like the message dialog's buttons; the
  dwell probes stay rounded). *(Square since 2026-10-31.)* A former
  `BS_DEFPUSHBUTTON` is re-registered with `DM_SETDEFID` so Enter still means
  it. Dwell SHALL stay off until `SSBUTTON_DIALOG_DWELL_ARM_MS` (750 ms, the
  same constant the message dialog uses, LOC-F32) after the call. When dwell
  is switched on after being off (this arming, or the message dialog's), the
  button SHALL note the cursor's screen position and ignore `WM_MOUSEMOVE`
  at exactly that position for dwell until the cursor moves: Windows sends
  such moves when windows change under a still cursor, and they must not
  start a dwell, so a dialog that opens under a resting cursor never answers
  itself. Gaze dwell (the gaze router) is not affected. *(Added 2026-11-02.)* The
  buttons are owned through a dialog subclass that frees them on
  `WM_NCDESTROY`; if the subclass cannot be installed nothing is converted.
  Hosts call it first in `WM_INITDIALOG` (before attaching tooltips or
  keeping `GetDlgItem` handles): Settings (SET-F19), the dwell window
  (REQ-F105), Add/Edit and text preview (CAT-F61). *(Added 2026-10-31.)*
  The text SHALL be the label the standard button showed: a single `&`
  (Windows' marker for the underlined shortcut letter) is dropped and `&&`
  becomes `&`, because an SSButton draws its text as written (a keyboard's
  `&` key must show). Windows' own dialogs use these markers, as in the
  colour dialog SimonSays Gaze converts; SimonSays' own dialog buttons have
  none. *(Added 2026-12-17.)*

### 6.9 Gaze dwell-click hosting (owned by DWELL-SPEC)

> These requirements describe only the **host contract**. The behavior is
> specified and owned by [`dwell.spec.md`](dwell.spec.md) §6.1/§6.2 — do not
> duplicate or renumber those `REQ-*` here.

- **BTN-F80 [Done]** THE SSButton SHALL serve as the dwell-click activation
  surface, providing `RouteGaze()` (static; arm the button under a gaze point),
  `GetTrackingPoint()` (via `GazeProviderChain` per the active mode), the
  `OnDwellMouseMove`/`StartDwell`/`UpdateDwell`/`CancelDwell` fixation state
  machine, the bottom-edge progress bar, per-instance `SetDwellEnabled()` opt-out,
  cooldown on real click, and the dwell-only "move away to re-arm" block
  (`NoteTrackingPoint`, dwell REQ-F95) — **all behavior per
  [`dwell.spec.md`](dwell.spec.md) §6.2**.
- **BTN-F81 [Done]** THE dwell shared types — `SSDwellConfig` (thread-safe
  process-wide singleton) and the `SSDwellMode` / `SSDwellModeSelection` /
  `SSButtonActivation` enums — SHALL be **declared in this module's headers**
  ([`include/SSButton.h`](../../include/SSButton.h)) and reused everywhere, per
  [`dwell.spec.md`](dwell.spec.md) §7.4. The control SHALL depend only on
  `SSDwellConfig` and `GazeProviderChain`, never on concrete providers or the
  detector.
- **BTN-F82 [Done*]** THE SSButton SHALL offer, per instance:
  `SetDwellRepeat( policy, timeMs )` with the policies `Once` (the default),
  `RepeatWhileHeld` and `SecondStage` of the `SSButtonDwellRepeat` enum;
  `SetDwellTimeMs( ms )` for a dwell time of its own (0, the default, uses
  the process-wide one); and the `WM_COMMAND` notification code
  `SSBN_DWELLSECONDSTAGE`, sent to the parent with the button's id when a
  second stage completes. A `timeMs` of 0 means `Once`. Setting a policy
  cancels a dwell in progress. The second stage's progress bar is drawn
  along the top edge. **Behavior per [`dwell.spec.md`](dwell.spec.md)
  REQ-F106 to REQ-F108.** A button on which none of these is set SHALL
  behave exactly as before they existed. *(Added 2026-11-16.)*

### 6.10 Non-functional

- **BTN-N01 [Done]** Win32 + C++ at the project standard (MSVC, toolset `v145`);
  SHALL NOT bump the standard. Links `d2d1.lib`, `dwrite.lib`, `msimg32.lib`,
  `windowscodecs.lib` (via `#pragma comment`) for the emoji/image pipelines and
  `AlphaBlend`, and `oleacc.lib` for `SSCheckbox`'s screen-reader annotation
  (BTN-F87) — all system DLLs, no third-party image library.
- **BTN-N02 [Done]** Rendering SHALL be flicker-free via full double-buffering.
- **BTN-N03 [Done]** SSButton instances are UI-thread affine; the **only**
  cross-thread surface is `SSDwellConfig` (atomics + a mutex-guarded color), so
  the detector/UI threads may read/write tuning concurrently.
- **BTN-N04 [Done]** No per-button or process leaks: icons (both the `HICON` and
  the WIC-decoded image DIB) are released on reconfig/destroy and transferred on
  move; the process-wide D2D/DWrite/WIC/GDI staging is released via
  `ReleaseSharedResources()`.
- **BTN-N05 [Done]** Identifiers and comments in English; user-visible strings
  are supplied by the host (the control renders given text), keeping localization
  in the host/localization layer.
- **BTN-N06 [Done]** THE SYSTEM SHALL treat a window as an SSButton only if it
  belongs to the calling process, whatever its class name. A screen point
  (gaze: `RouteGaze`, `UpdateGazeHover`) can land on a window of another
  application built from the same code; that window has the same class name
  and a `GWLP_USERDATA` pointer valid only in its own process, so it is
  ignored — no hover, no dwell, no dereference. *(Added 2026-11-14 after
  SimonSays crashed in gaze dwell with a second SSButton host on screen;
  AC-21.)*

### 6.11 SSCheckbox

*(Added 2026-11-22 at the developer's request: SimonSays' Settings dialog
and the Gaze / Dwell-click window had standard checkboxes, which dwell
cannot press.)*

- **BTN-F83 [Done] (subclass hooks)** SSButton SHALL have a virtual
  destructor and four protected virtual hooks that do nothing by default:
  `HandleMessage`, called first for every message, which may handle it;
  `OnBeforeClick`, called on every activation (mouse, keyboard, dwell,
  `Activate`) just before `BN_CLICKED` goes to the parent; `PaintMark`,
  called while painting after the background and border and before the icon
  and label, which may draw a mark and take its space from the content
  rect; and `AlwaysRearm`. WHEN a dwell fires on a button whose
  `AlwaysRearm()` is true, THE SYSTEM SHALL apply the block of
  [`dwell.spec.md`](dwell.spec.md) REQ-F95 even while "Move away to re-arm"
  is off. A button that overrides none of them SHALL behave as before.
- **BTN-F84 [Done] (look)** `SSCheckbox` SHALL be an SSButton with no border
  whose whole rect is the target, its label at the start (`BS_LEFT`,
  `BS_VCENTER` unless other alignment is given) after a square box: as tall
  as four fifths of the label font's height, the window colour inside (the
  button face when disabled), a frame in the text colour, and, when checked,
  a tick in the text colour. Hover, gaze hover, focus ring and dwell
  progress SHALL be SSButton's. Under `WS_EX_LAYOUTRTL` the box and label
  SHALL be mirrored with the window and the tick SHALL keep its shape, as in
  standard Windows checkboxes.
- **BTN-F85 [Done] (state)** It SHALL hold a checked state (`SetCheck`,
  `GetCheck`) and answer `BM_GETCHECK`, `BM_SETCHECK` and `BM_CLICK`, so
  `IsDlgButtonChecked`, `CheckDlgButton` and `SendDlgItemMessage` work on it
  as on a standard checkbox. Created as automatic (as `BS_AUTOCHECKBOX`), an
  activation SHALL flip the state before `BN_CLICKED` is sent; created as
  not automatic (as `BS_CHECKBOX`), the state SHALL change only when set.
- **BTN-F86 [Done] (activation)** A dwell SHALL change it once: its
  `AlwaysRearm()` is true. Space SHALL activate it; Enter SHALL press the
  dialog's default button (`DM_GETDEFID`, else `IDOK`), as for a standard
  checkbox.
- **BTN-F87 [Done] (screen readers)** It SHALL report itself to screen
  readers as a check box (`ROLE_SYSTEM_CHECKBUTTON`) with its checked,
  focused and unavailable states, through Windows' annotation service
  (`IAccPropServices`), updated on every change of state, focus or enabling,
  and SHALL raise `EVENT_OBJECT_STATECHANGE` when the checked state changes.
  Without COM on the thread it stays a plain button to them.
- **BTN-F88 [Done] (dialog conversion)**
  `SSCheckbox::ConvertDialogCheckboxes( hDlg )` SHALL replace each direct
  child of class `Button` with style `BS_AUTOCHECKBOX` or `BS_CHECKBOX` by an
  SSCheckbox with the same id, rect (mapped whole), text, font, checked
  state, `WS_VISIBLE`, `WS_TABSTOP`, `WS_GROUP`, `WS_DISABLED`,
  `BS_MULTILINE`, RTL extended styles and Tab position; the dialog owns them
  until `WM_NCDESTROY`; their dwell arms `SSBUTTON_DIALOG_DWELL_ARM_MS` after
  the call, as BTN-F75's. A checkbox that cannot be created SHALL stay as it
  was. SimonSays calls it in the Settings dialog and the Gaze / Dwell-click
  window, right after `ConvertDialogPushButtons`.

### 6.12 SSRadioButton

*(Added 2026-11-22 at the developer's request: the Gaze / Dwell-click
window's mode choices were standard radio buttons, which dwell cannot
choose.)*

- **BTN-F89 [Done] (look and role)** `SSRadioButton` SHALL be an
  `SSCheckbox` whose mark is a circle of the box's size, in the text colour
  with the window colour inside (the button face when disabled), with a dot
  in the text colour when chosen. Being symmetric, it needs nothing more
  under `WS_EX_LAYOUTRTL`. It SHALL report itself to screen readers as a
  radio button (`ROLE_SYSTEM_RADIOBUTTON`) with BTN-F87's states. For it,
  `SSCheckbox` SHALL have protected virtual hooks: `AccessibleRole`,
  `DrawMark` (the mark inside the box `PaintMark` placed) and
  `OnCheckChanged` (after `SetCheck` changed the state).
- **BTN-F90 [Done] (group and choosing)** Its group SHALL run from the
  nearest sibling with `WS_GROUP` at or before it to the next sibling with
  `WS_GROUP`, and hold the siblings that answer `DLGC_RADIOBUTTON` to
  `WM_GETDLGCODE`; it SHALL answer `DLGC_RADIOBUTTON | DLGC_BUTTON |
  DLGC_WANTALLKEYS`. Created as automatic (as `BS_AUTORADIOBUTTON`), an
  activation (mouse, Space, `BM_CLICK`, dwell) SHALL unchoose the rest of
  its group, then choose it, before `BN_CLICKED` is sent; choosing the chosen
  one SHALL change nothing (`BN_CLICKED` is still sent). Created as not
  automatic (as `BS_RADIOBUTTON`), its state SHALL change only when set.
  `BM_SETCHECK` SHALL set only its own state, as for a standard radio
  button, so `CheckRadioButton` and `IsDlgButtonChecked` work on it.
- **BTN-F91 [Done] (keyboard and Tab stop)** Up and Left SHALL move the
  focus to the previous radio button of the group that is enabled and
  visible, Down and Right to the next, wrapping round, and choose it (with
  `BM_CLICK`). Only the chosen radio button of a group SHALL have
  `WS_TABSTOP` (with none chosen, the first that is enabled and visible), so
  Tab lands on the choice; it SHALL follow every change of choice. Space,
  Enter and one change per look SHALL be as BTN-F86.
- **BTN-F92 [Done] (dwell opt-out)** `SetDwellAllowed( false )` on an
  SSCheckbox or SSRadioButton SHALL keep its dwell off, through the dialog's
  delayed arming too; the mouse and the keyboard still work.
  `SSCheckbox::AllowDialogItemDwell( hDlg, id, allowed )` SHALL do it on a
  control a dialog converter made, and return false for any other id.
- **BTN-F93 [Done] (dialog conversion)**
  `SSRadioButton::ConvertDialogRadioButtons( hDlg )` SHALL convert each
  `BS_AUTORADIOBUTTON` and `BS_RADIOBUTTON` as BTN-F88 converts checkboxes,
  `WS_GROUP` kept; the dialog owns them with its checkboxes, under the same
  owner and arming timer. Once a dialog's controls are converted, each SHALL
  get `OnCheckChanged` once, which places its group's Tab stop. SimonSays
  calls it in the Gaze / Dwell-click window after `ConvertDialogCheckboxes`,
  then keeps dwell off on **Off** ([`dwell.spec.md`](dwell.spec.md)
  REQ-F110).
- **BTN-F94 [Done] (framed look)** WHEN an SSCheckbox or SSRadioButton is
  created with `BS_PUSHLIKE`, it SHALL keep SSButton's border and
  background, so the whole target shows, with the box or circle and the
  label inside, the mark kept its own gap from the border as from the
  label. The dialog converters SHALL copy `BS_PUSHLIKE`. Without it the
  look SHALL be BTN-F84's. *(Added 2026-11-22 for SimonSays Gaze, whose
  Settings choices are large radio buttons: borderless, their size did not
  show. No SimonSays dialog uses it.)*

---

## 7. Architecture & components

### 7.1 Files

| File | Responsibility |
|---|---|
| [`include/SSButton.h`](../../include/SSButton.h) | `SSButton` class, `SSButtonConfig`, appearance enums; **also** `SSDwellConfig` + dwell enums (shared, per DWELL-SPEC §7.4). |
| [`src/SSButton.cpp`](../../src/SSButton.cpp) | Window proc, owner-draw paint pipeline, color-emoji D2D/DWrite statics, dwell state machine, `SSDwellConfig` impl. |
| [`include/SSCheckbox.h`](../../include/SSCheckbox.h) / [`src/SSCheckbox.cpp`](../../src/SSCheckbox.cpp) | `SSCheckbox` (§6.11): the box, the check state and its messages, the screen-reader annotation, the dwell opt-out, `ConvertDialogCheckboxes` and the converters' shared owner. |
| [`include/SSRadioButton.h`](../../include/SSRadioButton.h) / [`src/SSRadioButton.cpp`](../../src/SSRadioButton.cpp) | `SSRadioButton` (§6.12): the circle, the group, arrow keys, Tab stops, `ConvertDialogRadioButtons`. |

### 7.2 Internal structure

- **Window class & wndproc** — `RegisterWindowClass` + static `WindowProc`
  dispatching paint/input/focus/timer/lifecycle messages; instance recovered from
  `GWLP_USERDATA`.
- **Paint pipeline** — `Paint()` composes: parent-seed (rounded) → background →
  bevel border (`OutlineRect` / `OutlineRoundRect` lambdas) → content inset →
  icon/emoji → label → focus ring → dwell progress bar → `BitBlt`.
- **Color-emoji subsystem** — process-wide statics (`s_pD2DFactory` =
  `ID2D1Factory1`, `s_pDWriteFactory`, `s_pTextFmt`, DC render target + DIB
  staging), built lazily by `EnsureEmojiStaging`, drawn by `DrawEmoji`, freed by
  `ReleaseEmojiStaging` / `ReleaseSharedResources`.
- **Image-icon subsystem** — a lazily created process-wide `IWICImagingFactory`
  (`s_pWICFactory`, freed by `ReleaseSharedResources`); `LoadImageIconBitmap`
  decodes a `.png`/`.jpg` once into a per-button premultiplied 32-bpp DIB
  (`m_hImage`), size-capped per BTN-F13; `Paint()` composites it with
  `AlphaBlend`.
- **Dwell surface** — `SSDwellConfig` singleton + the per-instance fixation state
  and timer; arming via `WM_MOUSEMOVE` (cursor) or `RouteGaze` (HID).
- **Subclass hooks (BTN-F83)** — `HandleMessage`, `OnBeforeClick`,
  `PaintMark` and `AlwaysRearm`, virtual and empty in SSButton; `SSCheckbox`
  overrides them and adds `AccessibleRole`, `DrawMark` and `OnCheckChanged`
  for `SSRadioButton` (BTN-F89).

### 7.3 Dependency / layering rules

- The control depends on `stdafx.h`, the D2D/DWrite headers, and (for dwell)
  `GazeProviderChain` + `SSDwellConfig` only — **never** on concrete gaze
  providers, the HID reader, or the detector (enforces
  [`dwell.spec.md`](dwell.spec.md) §7.4).
- Hosts depend on `SSButton`; `SSButton` does not depend on any host.

---

## 8. Detailed design

### 8.1 Paint order
Parent background seed (Rounded only, via `WM_ERASEBKGND` to parent with a
viewport offset) → background fill → bevel (skipped if `borderWidth==0` or
`BS_FLAT` single outline) → content rect (inset by border; `(1,1)` offset when
pressed & Square) → the subclass's mark (`PaintMark`, BTN-F83; a
checkbox's box, a radio button's circle) → icon/emoji (auto-sized, edge-placed) → label (aligned;
multi-line measured for vertical placement) → dotted focus ring (focused &
enabled) → dwell progress strip → `BitBlt` to screen.

### 8.2 Color emoji invariants
Color glyphs require **all three** simultaneously: `ID2D1Factory1` (plain
`ID2D1Factory` DCRT ignores color fonts), `PREMULTIPLIED` alpha (IGNORE degrades
to monochrome), and `GRAYSCALE` text AA (ClearType cannot composite color onto a
transparent target). Draw goes through `ID2D1DeviceContext::DrawText` +
`ENABLE_COLOR_FONT`; absent that QI, a monochrome `DrawText` fallback is used.

### 8.3 State machine (input)
`Idle → (LBUTTONDOWN: capture+pressed) → LBUTTONUP inside → fire(Mouse)`; keyboard
`Space/Enter down → pressed → up → fire(Keyboard)`; on a repeat or second-stage
button a finger or pen `POINTERDOWN: pressed (no mouse capture) → POINTERUP
inside → fire(Mouse)` (BTN-F96); `MOUSELEAVE` (not for a finger's press) /
`KILLFOCUS` clear transient state. Dwell adds a parallel timer-driven path — see
[`dwell.spec.md`](dwell.spec.md) §8.1.

### 8.4 Dwell hosting — see [`dwell.spec.md`](dwell.spec.md) §8.1–§8.3.

### 8.5 Image icon decode (.png/.jpg)
Decode chain (all `HRESULT`s checked, any failure → no icon):
`CreateDecoderFromFilename` → `GetFrame(0)` → `GetSize` (header only) →
*(only if longest side > cap)* `IWICBitmapScaler`(Fant, aspect-preserving) →
`WICConvertBitmapSource`-equivalent `IWICFormatConverter` to
`GUID_WICPixelFormat32bppPBGRA` → `CopyPixels` into a top-down 32-bpp DIB
section. `32bppPBGRA` is premultiplied BGRA — exactly what
`AlphaBlend(AC_SRC_ALPHA)` consumes; opaque sources (`.jpg`) convert with
alpha = 255. COM is already initialized apartment-threaded on the UI thread at
startup (`main.cpp`), which WIC requires.

---

## 9. Data model & persistence

- `SSButton` itself holds **no persistent state**; appearance comes from the
  host-supplied `SSButtonConfig` each session.
- The shared `SSDwellConfig` tuning **is** persisted, but via the dwell/registry
  path — see [`dwell.spec.md`](dwell.spec.md) §9 and
  [`persistence.spec.md`](persistence.spec.md). This module does not own that
  storage. *(§9 otherwise N/A for the control.)*

---

## 10. Key interfaces

```cpp
// Lifecycle / creation
static bool RegisterWindowClass(HINSTANCE);
HWND Create(HWND parent, HINSTANCE, int id, const std::wstring& text,
            int x, int y, int w, int h, DWORD style, DWORD exStyle = 0,
            const SSButtonConfig& config = {});
static void ReleaseSharedResources();          // call once at shutdown

// Appearance
const SSButtonConfig& GetConfig() const; void SetConfig(const SSButtonConfig&);
void SetColors(COLORREF bg, COLORREF text=CLR_NONE, COLORREF hover=CLR_NONE,
               COLORREF pressed=CLR_NONE, COLORREF disabled=CLR_NONE);
void SetSystemColors(bool includeTextColor=false);
void SetIcon(const std::wstring& iconPath, int size=0, bool updatePos=false,   // .ico/.png/.jpg/.jpeg
             SSButtonIconPosition=SSButtonIconPosition::Left);
void SetEmoji(const std::wstring& emoji, int size=0, bool updatePos=false,
              SSButtonIconPosition=SSButtonIconPosition::Left);
void NoIcon();
void SetFont(HFONT, bool redraw=true);
void SetText(const std::wstring&); const std::wstring& GetText() const;
void SetDisplayText(const std::wstring&, HFONT = nullptr); // BTN-F47
void SetStyle(DWORD style, bool reframe=true);
void updateRtlExStyle(bool isRtl);

// Geometry / state
void SetPos(int,int,int,int, UINT swpFlags=SWP_NOZORDER|SWP_NOACTIVATE);
void Invalidate(bool eraseBackground=true);
void SetFocus(); void SetEnabled(bool); bool IsEnabled() const;
bool IsValid() const; void Show(bool=true); void Hide(); void Destroy();
bool GetWindowRect(RECT&) const;

// Activation / dwell host
SSButtonActivation GetLastActivation() const;  // None/Mouse/Keyboard/Dwell
void SetDwellEnabled(bool); bool IsDwellEnabled() const;
static bool RouteGaze(POINT screenPt);         // owned by DWELL-SPEC

// Subclass hooks (BTN-F83), protected
virtual bool HandleMessage(HWND, UINT, WPARAM, LPARAM, LRESULT& result);
virtual void OnBeforeClick();
virtual void PaintMark(HDC, RECT& contentRc, bool isEnabled, COLORREF textColor);
virtual bool AlwaysRearm() const;
void Activate(SSButtonActivation source);      // OnBeforeClick, then BN_CLICKED

// SSCheckbox (BTN-F84 to BTN-F88)
HWND Create(HWND parent, HINSTANCE, int id, const std::wstring& text,
            int x, int y, int w, int h, DWORD style, DWORD exStyle = 0,
            bool autoCheck = true);
void SetCheck(bool); bool GetCheck() const;
static void ConvertDialogCheckboxes(HWND hDlg);
void SetDwellAllowed(bool); bool IsDwellAllowed() const;         // BTN-F92
static bool AllowDialogItemDwell(HWND hDlg, int id, bool allowed); // BTN-F92
// protected (BTN-F89)
virtual LONG AccessibleRole() const;
virtual void DrawMark(HDC, const RECT& box, int size, bool isEnabled, COLORREF textColor);
virtual void OnCheckChanged();

// SSRadioButton (BTN-F89 to BTN-F93): SSCheckbox's interface, plus
static void ConvertDialogRadioButtons(HWND hDlg);
```

Configuration types: `SSButtonConfig`; enums `SSButtonBackground`,
`SSButtonTextColor`, `SSButtonBorderStyle`, `SSButtonIconType`,
`SSButtonIconPosition`, `SSButtonActivation`. Shared dwell types (see
DWELL-SPEC): `SSDwellConfig`, `SSDwellMode`, `SSDwellModeSelection`.

---

## 11. UI specification (visual anatomy)

A rendered SSButton, outer→inner: **bevel/flat/rounded border** → **background**
(state-colored) → **icon/emoji** at one edge or centered → **label** (aligned;
multi-line aware; suppressed when the icon is centered under smart layout) →
**dotted focus ring**
(when focused) → **dwell progress bar** (bottom
edge, while dwelling). Honors `BS_FLAT`, `BS_MULTILINE`, `BS_LEFT/RIGHT/CENTER`,
`BS_TOP/BOTTOM/VCENTER`, `WS_TABSTOP`, and RTL ex-styles; unspecified text axes
center within the icon-reduced content area (label centered in the space left
by the icon). No control-owned dialog (it is a child control placed by hosts).

---

## 12. Configuration & tuning constants (single source of each)

| Constant | Value | Where |
|---|---|---|
| Window class name | `"SSButton"` | `SSButton.h` `SSBUTTON_CLASS` |
| Default icon size | 64 px | `SSButton.h` `SSBUTTON_ICON_DEFAULT_SIZE` |
| Image decode cap (longest side) | 256 px (default; runtime module variable `s_iconMaxDecodeSize`) | `SSButton.h` `SSBUTTON_ICON_MAX_DECODE_SIZE` |
| Label length cap | 1024 characters (ellipsis when truncated; USER32's own limit is 65,535) | `SSButton.h` `SSBUTTON_MAX_TEXT_LENGTH` |
| Dwell timer id | `0xD3E11` | `SSButton.cpp` `SSBUTTON_DWELL_TIMER_ID` |
| Dwell timer interval | 33 ms (~30 fps) | `SSButton.cpp` `SSBUTTON_DWELL_INTERVAL` |
| Progress bar height | 4 px | `SSButton.cpp` `SSBUTTON_DWELL_BAR_HEIGHT` |
| Hover/pressed/disabled deltas | +18 / −25 / +20 | `SSButton.cpp` `SetColors`/`SetSystemColors` |
| Border brightness factors | 1.45 / 1.15 / 0.75 / 0.55 | `SSButton.cpp` `SetColors` |
| Border width clamp | `[0, 2]` | `SSButton.cpp` `SetConfig` |
| Config defaults | cornerRadius 6, borderWidth 2, iconPadding 2 (border to icon, and icon to label), iconSize 0 (auto) | `SSButton.h` `SSButtonConfig` |
| Emoji target DPI | 96 (DIP==px) | `SSButton.cpp` `EnsureEmojiStaging` |
| Dwell tuning defaults | time 500 ms, tol 35 px (25 from 2026-11-25 to 2026-11-27), cooldown 300 ms, lock-on 250 ms, LeaveGrace 150 ms, margin 10 px, re-arm on leave on, color `RGB(0,120,215)` | `SSButton.h` `SSDwellConfig` — *owned by [`dwell.spec.md`](dwell.spec.md) §9* |

---

## 13. Diagnostics

N/A — the control has no diagnostic dump of its own. (HID/gaze diagnostics live in
[`dwell.spec.md`](dwell.spec.md) §13.)

---

## 14. Edge cases & error handling

- All `HWND`-touching wrappers are **no-ops without a window**.
- Class already registered by a prior instance → `ERROR_CLASS_ALREADY_EXISTS`
  treated as success.
- `D2DERR_RECREATE_TARGET` from the emoji target → staging released and rebuilt
  on next paint; the D2D/DWrite factories are **not** torn down.
- Null `WM_SETTEXT` lParam → empty label.
- Disabled button (`WM_ENABLE` false) cancels any in-progress dwell.
- `WM_CAPTURECHANGED` to another window clears the pressed state.
- A finger or pen contact that is cancelled (`POINTER_FLAG_CANCELED`) or
  lost (`WM_POINTERCAPTURECHANGED`) ends its press without a click; a second
  finger and a pen's barrel button are left to Windows (BTN-F96).
- Moved-from SSButton will not destroy the (now re-owned) HWND.
- Zero-size icon area (`autoSize <= 0`) → icon/emoji skipped, label fills.
- Missing/corrupt/undecodable `.png`/`.jpg` icon file → no icon, no crash
  (BTN-F14); an oversized image decodes at ≤ the cap (BTN-F13).
- WIC factory creation failure (e.g. COM unavailable) → no icon, no crash.

---

## 15. Acceptance criteria (testable)

- **AC-1 (BTN-F01/F02) [Pass]** Creating multiple SSButtons registers the class
  once; a `Create` after the class exists still succeeds.
- **AC-2 (BTN-F20/F21) [Pass]** Rendering is flicker-free; a `Rounded` button
  shows the parent background through its corners (not black).
- **AC-3 (BTN-F22/F23/F25) [Pass]** Background tracks disabled/pressed/hover/focus
  state; bevel inverts when pressed; a dotted focus ring shows when focused.
- **AC-4 (BTN-F30–F34) [Pass]** Emoji render in **color** on Win8.1+, monochrome
  on older systems, grey when disabled; icon/emoji honor Left/Right/Top/Bottom
  and auto-size when `iconSize==0`; a `.png` icon renders with its alpha and a
  `.jpg` renders opaque, both aspect-fit and scaled with the button.
- **AC-5 (BTN-F40/F41/F42) [Pass]** Label honors `BS_*` alignment; `BS_MULTILINE`
  wraps and vertically positions; disabled text is grayed.
- **AC-11 (BTN-F45) [Pass]** With no explicit `BS_*` bits: an icon-`Top`
  button centers its caption in the band below the icon (single- and
  multi-line), icon-`Left` centers the text in the band beside the icon, a
  no-icon button centers on both axes; an explicit `text-layout:top` pins the
  caption to the top of the leftover band.
- **AC-12 (BTN-F30) [Pass]** An icon at position `Center` with smart layout
  renders centered with **no** caption (icon-only); adding an explicit
  `text-layout` (e.g. `bottom`) brings the caption back, drawn at that
  alignment over the centered icon; the same via a board's
  `category-icon-position:center` / `phrase-icon-position:center`; a `Center`
  position on a text-only button (no icon) just shows the centered text.
- **AC-6 (BTN-F60–F62/F65) [Pass]** Mouse-release-inside and Space/Enter each post
  `BN_CLICKED`, and `GetLastActivation()` reports the matching source.
- **AC-7 (BTN-F70/F71) [Pass]** F-keys reach the parent (host hotkeys fire) while
  `Tab` still navigates; SSButton reports `DLGC_BUTTON|DLGC_WANTALLKEYS`.
- **AC-8 (BTN-F72) [Pass]** With RTL ex-styles set, a logical-`Left` icon renders
  on the visual right.
- **AC-9 (BTN-F80/F81/N03) [Pass]** Dwell hosting works while SSButton references
  only `SSDwellConfig`/`GazeProviderChain` (compile-time check); dwell behavior
  per [`dwell.spec.md`](dwell.spec.md) AC-1..AC-9.
- **AC-10 (BTN-N02/N04) [Pass]** No flicker; icons freed on reconfig/destroy;
  `ReleaseSharedResources()` frees D2D/DWrite/WIC/GDI singletons at shutdown.
- **AC-13 (BTN-F13/F14) [Pass]** An image larger than the decode cap loads as
  a bitmap of at most cap×cap (aspect preserved); a corrupt or missing
  `.png`/`.jpg` leaves the button icon-less with no crash. *(Verified manually
  on `x64\Release`, 2026-07-11.)*
- **AC-14 (BTN-F47) [Pass]** On a vertical taskbar the main window's
  `Categories` and `Play` buttons draw only their symbols, while Narrator (or
  Inspect) still reports their full localized names; on a horizontal taskbar
  they draw their labels as before. *(Verified manually by the developer on
  `Release` with Narrator, 2026-10-11.)*
- **AC-15 (BTN-F30 amended) [Pass]** With the shipped Morse and Spelling
  boards (`phrase-icon-position:top`, no `icon-size`), each letter icon is about
  the size of a NATO key's icon and the label below it stays fully visible;
  Yes / No icons still fill most of their large keys with the label readable;
  the Fitzgerald Key example (board-style.spec.md Appendix A) still looks
  right; resizing or zooming the Categories window rescales them. Left-icon
  buttons look exactly as before. *(Confirmed by the developer 2026-10-16;
  the Spelling and Morse boards then moved to the default left icon
  position.)*
- **AC-16 (BTN-F66) [Pass]** In gaze dwell, the button under the gaze shows
  the hover color, only one at a time; it clears when the gaze leaves (after a
  blink-length gap) or gaze dwell ends; closing a window whose button was
  highlighted causes no error. Mouse hover looks exactly as before. *(Confirmed
  by the developer with dwell AC-39/AC-40, 2026-10-24.)*
- **AC-17 (BTN-F74) [Pass]** With an SSButton focused, Esc closes the
  message dialog as Cancel (or OK on an OK-only box) and closes the dwell
  window as Cancel; Esc on a focused phrase or category button hides the
  Categories window. *(Scripted on `Release\SimonSays.exe`, 2026-11-02; Esc
  also cancels the Edit dialog.)*
- **AC-18 (BTN-F75) [Pass — RTL note]** In Settings, the dwell window, Add/Edit and
  text preview every push button is an SSButton (no standard push button
  left) that clicks, Tabs and answers Enter / Esc as before; labels follow the
  UI language, Arabic is mirrored; Test Voice, Listen settings (and its
  tooltip), Help, Progress color, Save diagnostic report and Reset still work.
  *(2026-11-02, English and Arabic: no standard push button left; real clicks
  on Test Voice, Listen settings, Gaze / Dwell-click, Progress color, Save
  diagnostic report and Reset work; Enter = OK from a list, Enter on a focused
  button presses it. Tab first failed — it did nothing on a focused dialog
  button — and was fixed in BTN-F74; Tab / Shift+Tab now move between OK and
  Cancel in Settings, the dwell window, Edit and the message box. A real
  click on Help opened the Spanish help page in the browser, and resting the
  pointer on Listen settings showed its Spanish tooltip. Edit,
  Add and text preview are not mirrored in Arabic; they never were, see
  `TODO`.)*
- **AC-19 (BTN-F75) [Pass]** With mouse dwell on, resting on a dialog
  button fires it, but not in the first 750 ms after the dialog opens; in the
  dwell window OK still saves, Cancel still restores and Reset still resets.
- **AC-20 (BTN-F75, LOC-F32) [Pass]** With mouse dwell on and the cursor
  resting where a delete confirmation's button appears, the box stays open
  for 6 s in 3 of 3 runs; moving the cursor onto **No** then answers it by
  dwell. *(Before the fix it answered itself after 3–4 s in 2 of 3 runs,
  2026-11-02.)*
- **AC-21 (BTN-N06) [Pass]** With a second process showing an SSButton, a
  process that calls `UpdateGazeHover` and `RouteGaze` with a point on that
  button keeps running, and `RouteGaze` returns false. *(2026-11-14, with a
  throwaway two-host harness compiling this file — a 32-bit caller and a
  64-bit button owner: before the fix the caller ended with access violation
  0xC0000005 inside `UpdateGazeHover`; after it, it survived and returned
  false, and the harness's own button still dwelled. Then in SimonSays
  itself, same day: the Release Win32 build with the fix, in gaze dwell on
  a Tobii tracker, stayed open while the developer looked at the harness's
  button, away and back; the installed 0.7 without the fix crashed in the
  same situation, three times that day.)*
- **AC-22 (BTN-F82) [Pass — cursor dwell]** A button on which no repeat policy
  and no own dwell time is set dwells as before: it fires once under a
  resting pointer, not again until the pointer has moved away, and not on a
  brief touch. The three behaviors themselves: [`dwell.spec.md`](dwell.spec.md)
  AC-52 to AC-54. *(2026-11-16, the two-host harness of AC-21 rebuilt on the
  changed file, its five-step cursor self-test: 0, 1, still 1, 2, still 2,
  as before the change. Then in SimonSays itself, same day: the developer
  built Debug and Release Win32 in Visual Studio, clean, and reported its
  buttons dwelling as before.)*
- **AC-23 (BTN-F30 amended 2026-11-19) [Pass]** A `Left`, `Right`, `Top`
  and `Bottom` icon each sits `iconPadding` px inside the border on its own
  edge, and the label begins `iconPadding` px beyond the icon; an auto-sized
  icon keeps its size; a `Center` icon is unchanged. In SimonSays, phrase and
  category icons move 2 px away from the edge and nothing else changes,
  including the Morse and Spelling boards (AC-15) and an Arabic or Hebrew
  layout, where a logical-`Left` icon stays at the right (AC-8).
  *(2026-11-19: Debug and Release Win32 and Release x64 built clean; the
  developer reported SimonSays working well with the change. In SimonSays
  Gaze, a picture of its panel showed the icons 12 px inside the border.)*
- **AC-24 (BTN-F67) [Pass]** On a button set to `SecondStage`, a left-button
  press held for `furtherMs` fires the click and then
  `SSBN_DWELLSECONDSTAGE`, and the release fires nothing more; a shorter
  press is one click on release. On a button set to `RepeatWhileHeld`, a
  held press fires every `intervalMs` and stops on release; moving off the
  button while pressed fires nothing. A button set to fire once fires once,
  on release, however long it is held; a quick double click fires twice.
  *(2026-11-21, scripted with the real mouse through SimonSays Gaze's
  keyboard, Debug build, dwell off: "e" held 1.1 s typed "e" and opened its
  variants, and clicking "é" replaced it; 0.3 s typed one "e"; Backspace
  held 1.6 s deleted 4 characters and none after the release; "q" held
  1.2 s typed one "q"; "l" double-clicked typed "ll"; pressing Backspace and
  moving off deleted nothing. Debug and Release Win32 and x64 built with no
  new warning.)*
- **AC-25 (REQ-F106, BTN-F67) [Pass]** A held repeat keeps its interval on
  average: over a hold, the number of repeats is the hold time divided by
  the interval. *(2026-11-21, scripted with the real mouse through
  SimonSays Gaze's keyboard, Debug build, dwell off: Backspace at 0.3 s
  held 1.6 s deleted 5, where it deleted 4 before; Left at 0.15 s held
  1.6 s moved 10 places, where it moved 8; 0.8 s and 0.5 s held 1.8 s gave
  2 and 3. The gaze repeat shares the change and was not scripted.
  Debug and Release Win32 and x64 built with no new warning.)*
- **AC-26 (BTN-F84, BTN-F85, BTN-F88) [Pass]** In SimonSays' Settings
  dialog the ten checkboxes, and the re-arm checkbox of the Gaze /
  Dwell-click window, are SSCheckboxes at their old places showing the
  stored state; `BM_CLICK`, a mouse click on the far end of the label and
  Space each flip it; `BM_SETCHECK` sets it; Cancel stores nothing.
  *(2026-11-22, scripted against SimonSays' Debug Win32 build with dwell
  forced off and the whole `HKCU\SOFTWARE\SimonSays` key exported before
  and imported after: all of it; the registry came back as it was.)*
- **AC-27 (BTN-F84) [Pass]** With `WS_EX_LAYOUTRTL` the box is at the right
  and the label to its left, and the tick reads as in a left-to-right
  window. *(2026-11-22, the same run: the style set on two checkboxes of the
  Settings dialog, pictures compared at 8x.)*
- **AC-28 (BTN-F87) [Pass]** A screen reader reads each checkbox as a check
  box, checked or not as shown, and the state follows a change. *(2026-11-22,
  the same run, read through MSAA: role 44 (`ROLE_SYSTEM_CHECKBUTTON`), the
  checked state on exactly the checked ones and after `BM_CLICK`. Not tried
  with Narrator or NVDA.)*
- **AC-29 (BTN-F83, BTN-F86) [Pass]** By gaze, one look at a checkbox
  changes it once, with "Move away before dwell can activate again" on and
  off; Enter on a focused checkbox presses the dialog's default button.
  *(2026-11-22, the developer, by gaze in SimonSays: the Settings dialog and
  the Gaze / Dwell-click window. Enter not scripted: it would store the
  settings.)*
- **AC-30 (BTN-F83) [Pass]** Buttons that override no hook behave as
  before. *(2026-11-22, SimonSays Gaze on this commit through its submodule,
  x64 Debug: its mouse-hold (11 cases), repeat and layout tests, 0 failures.
  Its Gaze / Dwell-click window shows the re-arm checkbox as an SSCheckbox,
  and `BM_CLICK` flips it.)*
- **AC-31 (BTN-F89, BTN-F90, BTN-F93) [Pass]** In the Gaze / Dwell-click
  window the four mode choices are SSRadioButtons at their old places
  showing the stored choice, read by a screen reader as radio buttons with
  the chosen one selected; `BM_CLICK` chooses one and unchooses the rest,
  `BM_CLICK` on the chosen one changes nothing, and `CheckRadioButton` works.
  *(2026-11-22, `check_radio.ps1` against the Debug Win32 build, dwell
  forced off and the whole SimonSays registry key exported and imported
  back unchanged: role 45 (`ROLE_SYSTEM_RADIOBUTTON`), stored Off and
  stored Mouse cursor both shown. The checkbox test, rerun after the
  changes to `SSCheckbox`: 0 failures.)*
- **AC-32 (BTN-F91) [Pass]** Down and Right choose the next choice, Up and
  Left the previous one, wrapping round and skipping a disabled HID choice;
  the focus moves with them; the Tab stop is on the chosen one after a
  click, `CheckRadioButton` and the arrows. *(2026-11-22, the same run; the
  keys sent to the control as messages, Tab itself not pressed.)*
- **AC-33 (BTN-F89) [Pass]** With `WS_EX_LAYOUTRTL` the circle is at the
  right of the label. *(2026-11-22, the same run, a picture.)*
- **AC-34 (BTN-F92, DWELL REQ-F110) [Pass — cursor dwell]** In cursor dwell,
  resting on Automatic chooses it, resting on Off chooses nothing, then
  resting on Mouse cursor chooses it; Off still answers a click.
  *(2026-11-22, the same script, three runs: the first missed its first
  rest, on Automatic (it was not chosen); the next two passed every step,
  one of them resting on Automatic first again. A fourth run, the same day,
  missed again, the re-arm checkbox included. Cause: while the window is
  open it forces HID dwell whenever the tracker streams gaze
  ([`dwell.spec.md`](dwell.spec.md) REQ-F64), so a pointer resting there
  counts only while no one is in front of the tracker; the runs that
  passed had no gaze. Not a fault of the control; such runs need the
  tracker to see no one.)*
- **AC-35 (BTN-F89 to BTN-F93) [Pass]** By gaze, one look at a mode
  chooses it once and looking at Off does nothing; Enter on a focused
  choice presses OK. *(2026-11-22, the developer, by gaze in SimonSays; no
  missed look reported. SimonSays Gaze's tests follow the submodule
  update.)*
  *Note (2026-11-28, at `83f52f4`, cursor dwell, nobody in front of the
  tracker): a pointer resting on the dwell window's re-arm checkbox
  (BTN-F88) ticked or unticked it 42 times in 43 in SimonSays (Debug
  Win32, about 1.1 s each) and 4 in 4 in SimonSays Gaze; resting on a mode
  choice chose it, 2 in 2 in SimonSays. The one miss, early in the first run, a second
  rest on the checkbox's centre right after the first fired there, did not
  come back, the same rest repeated included; 30 rests with a temporary
  trace of why a dwell does or does not start showed only starts and
  fires. Cause not found; the trace was removed.*
- **AC-36 (BTN-F94) [Pending]** A checkbox or radio button with
  `BS_PUSHLIKE` shows SSButton's border and background, the mark and label
  inside, and behaves as without it; one without it looks as before.
  *(2026-11-22: SimonSays builds clean in its four configurations, and its
  checkbox test passes unchanged; its radio test's dwell steps need the
  tracker to see no one, AC-34. The framed look is to be seen in SimonSays
  Gaze's Settings and Typing windows after the submodule update.)*
- **AC-37 (BTN-F95) [Pass]** With `SetNoActivate( true )`, a click on the
  button fires it while the foreground window and the keyboard focus stay
  where they were; without it (the default), a click activates the button's
  window and focuses the button as before. *(Scripted 2026-12-05 on
  `Release\SimonSays.exe` with SimonSays' input flyout open: a click on
  `Play` while it spoke stopped the speech, and a click on the preview never
  hid the flyout, which stayed the foreground window with the keyboard focus
  in its box and its caret where it was. With the flyout closed (the
  default), a click on `Play` made the bar the foreground window and played,
  and a click on `Categories`, which never sets it, still activated the bar.
  That the default click puts the focus on the button itself was not
  measured.)*
- **AC-38 (BTN-F96) [Pass]** On buttons set to a second stage and to repeat
  while held, a finger and a pen press at contact and release at lift: a tap
  fires once, a hold fires as the left mouse button's does (BTN-F67), the
  focus stays where it was, and no right click or menu follows; a button
  that fires once still gets Windows' handling. *(Scripted 2026-12-09
  through SimonSays Gaze's keyboard, built with this `SSButton`, with
  Windows' simulated touch and pen (`InjectSyntheticPointerInput`; its
  `spikes/spk-13/check_touch_pen.ps1`), each the same as the mouse: taps
  on a, b and c typed "abc", a double tap on a "aa"; e held 2.5 s typed e
  and opened its variants, the first of which gave é; Backspace held 3 s
  removed 9 of 30 characters (the mouse 10). The text box kept the focus
  throughout, and no menu or Windows touch keyboard appeared. b, which
  fires once, held 2 s typed nothing (Windows' right click, unchanged; the
  mouse types b on release), and a pen tap with its barrel button held
  typed nothing. The mouse gave the same results as before the change.)*
- **AC-39 (BTN-F75) [Pass]** A converted button whose standard text holds
  `&x` shows `x`, and one holding `&&` shows `&`: in Windows' colour dialog
  (Spanish) the labels read "Definir colores personalizados >>" and "Agregar
  a los colores personalizados", with no `&`. SimonSays' Settings, dwell
  window, Add/Edit and text preview show the same labels as before.
  *(2026-12-17, scripted through SimonSays Gaze's colour dialog, x64 Debug:
  the converted labels read as above, none with `&`, and so did the
  picture; before the fix the picture showed "De&finir…" and "Agr&egar…".
  SimonSays' own labels cannot change: neither `include/localized_strings.h`
  nor the dialog resources hold an `&`.)*
- **AC-40 (BTN-F97) [Pass]** A button highlighted when its window is
  destroyed shows its base colour when a window is created again from the
  same object with the mouse and the gaze elsewhere; it is then highlighted
  and cleared as any other. *(2026-12-25, scripted through SimonSays Gaze's
  action panel, built with this `SSButton` (its
  `scripts/checks/check_panel.ps1`), x64 Debug, cursor dwell, 100 %:
  without the fix, five of the seven buttons shown came back highlighted and
  leaving one did not clear it; with it, none, and leaving cleared it. By
  gaze, developer, the same day, SimonSays Gaze x64 Release: as expected.)*

Build gate: Debug **and** Release Win32 compile clean (apart from pre-existing
warnings noted project-wide).

---

## 16. Implementation status matrix

| Area | Status | Notes |
|---|---|---|
| Window class + lifecycle + move semantics | ✅ Done | `GWLP_USERDATA` re-pointed on move |
| Owner-draw paint (double-buffered) | ✅ Done | Square / Rounded / Flat |
| State color model + theme refresh | ✅ Done | Custom + system-derived |
| Bevel border + dotted focus ring | ✅ Done | Raised/sunken; rounded via AngleArc |
| Standard file icon (`.ico`/`.png`/`.jpg`) | ✅ Done | `.ico` via `DrawIconEx`; `.png`/`.jpg` via WIC → premultiplied DIB → `AlphaBlend`, aspect-fit, decode capped |
| Icon positions incl. `Center` (icon-only) | ✅ Done | Left/Right/Top/Bottom + centered, label suppressed; top/bottom auto-size capped by one label line since 2026-10-16 (AC-15 Pass); the icon is kept `iconPadding` inside the border since 2026-11-19 (AC-23 Pass) |
| Color emoji pipeline | ⚠️ Done\* | Color needs Factory1 + Win8.1+; monochrome fallback |
| Emoji DPI lock + size cache | ⚠️ Done\* | 96-DPI / px==DIP assumes DPI-unaware process |
| Label alignment + multiline + grayed disabled | ✅ Done | |
| Display text (drawn label ≠ accessible name) | ✅ Done | BTN-F47; AC-14 verified 2026-10-11 |
| Label length clamp | ✅ Done | BTN-F46; 1024 chars + ellipsis; harness-verified against the real `ClampButtonText` and confirmed on a real board, 2026-09-25 |
| Smart text layout (label centered in leftover area; default) | ✅ Done | Unspecified axes center in the icon-reduced content rect |
| External font (`WM_SETFONT`/`GETFONT`) | ✅ Done | Not owned |
| Mouse / keyboard / focus activation + `BN_CLICKED` | ✅ Done | Activation source tracked |
| Gaze hover (BTN-F66) | ✅ Done | 2026-10-24; AC-16 Pass |
| Press and hold with the mouse on repeat / second-stage buttons (BTN-F67) | ✅ Done | 2026-11-21; AC-24 Pass, scripted through SimonSays Gaze; no SimonSays button uses these policies |
| Other processes' SSButton windows ignored (BTN-N06) | ✅ Done | 2026-11-14; AC-21 Pass (harness and SimonSays in gaze dwell) |
| Dialog integration (dlgcode, F-key forward) | ✅ Done | F1–F24 → parent; Tab navigates |
| RTL (`updateRtlExStyle`) | ✅ Done | GDI mirroring |
| Dwell-click hosting | ✅ Done | Behavior owned by DWELL-SPEC |
| Per-button dwell repeat, second stage and dwell time (BTN-F82) | ⚠️ Done* | 2026-11-16: opt-in, default unchanged; AC-22 and DWELL AC-52 to AC-54 Pass in cursor dwell on a throwaway harness; SimonSays builds clean and its buttons dwell as before (developer). The three behaviors are not run in gaze dwell; no SimonSays button uses them |
| Shared D2D/DWrite/GDI resource release | ✅ Done | `ReleaseSharedResources()` |
| Subclass hooks (BTN-F83) | ✅ Done | 2026-11-22; used by `SSCheckbox`; AC-30 Pass (other buttons unchanged, SimonSays Gaze tests) |
| `SSCheckbox` and its dialog conversion (BTN-F84 to BTN-F88) | ⚠️ Done* | 2026-11-22: the Settings dialog and the Gaze / Dwell-click window; AC-26 to AC-28 Pass (scripted), AC-29 Pass (dwell and Enter, by the developer) |
| `SSRadioButton`, its dialog conversion and the dwell opt-out (BTN-F89 to BTN-F93) | ⚠️ Done* | 2026-11-22: the Gaze / Dwell-click window's mode choices, Off kept out of dwell; AC-31 to AC-33 Pass (scripted), AC-34 Pass in cursor dwell (misses explained: REQ-F64 forces HID dwell while the tracker sees someone), AC-35 Pass (by gaze, the developer) |
| Framed look with `BS_PUSHLIKE` (BTN-F94) | ⚠️ Done* | 2026-11-22: builds; no SimonSays dialog uses it; AC-36 Pending (SimonSays Gaze) |
| No-activate click (BTN-F95) | ✅ Done | 2026-12-05: the bar's preview and `Play` while the input flyout is open; AC-37 scripted 2026-12-05 |
| Touch and pen hold on repeat / second-stage buttons (BTN-F96) | ⚠️ Done* | 2026-12-09: AC-38 scripted through SimonSays Gaze with simulated touch and pen; no SimonSays button uses these policies |
| No state left over when a window is created again (BTN-F97) | ✅ Done | 2026-12-25; AC-40 Pass, through SimonSays Gaze: scripted with the mouse, and by gaze |

---

## 17. Known limitations & provisional items

- **Color emoji needs `ID2D1Factory1` + Windows 8.1+**; older systems fall back to
  monochrome (BTN-F32/F33).
- **Emoji rendering is DPI-locked at 96** and assumes a DPI-unaware process (px==
  DIP); consistent with [`dwell.spec.md`](dwell.spec.md) REQ-F72 but not correct
  under per-monitor-v2 DPI.
- **Emoji staging cache holds a single size** (last w×h); alternating emoji sizes
  rebuild the staging surface each time.
- **`borderWidth` is capped at 2**; thicker borders are not supported by design.
- **`.jpg` icons have no alpha channel** — they render as opaque rectangles
  (alpha 255 after conversion); use `.png` for transparency.
- **Image icons sharper than the decode cap are not preserved**: a button larger
  than the cap (default 256 px) upscales the capped bitmap in the blit (slight
  softening). `.svg` is **not** supported (WIC has no SVG codec; see §18).
- **One dwell timer per button** (fixed timer id) — a button dwells one fixation
  at a time.
- **Focus uses the hover color** for its background (BTN-F22) — see §19.
- **Touch and pen holds (BTN-F96) were tested with simulated input only**, not
  on a real touch screen or with a real pen; two fingers at once were not
  tested.

---

## 18. Future work / out of scope

- Per-monitor-v2 DPI awareness for the emoji pipeline (coordinate with the
  app-wide DPI model in [`dwell.spec.md`](dwell.spec.md) §17/§18).
- Optional dark-mode / themed palette presets.
- **SVG icon support** — would need `ID2D1SvgDocument` (Win10 1703+, subset of
  SVG, needs its own pre-1703 fallback) or a third-party rasterizer (new
  dependency, against the engineering guidelines); revisit only on real demand.
- (Out of scope here) dwell-click enhancements — tracked in
  [`dwell.spec.md`](dwell.spec.md) §18.

---

## 19. Open questions

1. **Focus vs. hover color** — `ResolvedBgColor` returns the hover color for a
   focused-but-not-hovered button (BTN-F22). Intended, or should focus have its
   own shade?
2. **Pressed content offset** — the `(1,1)` press shift applies to `Square` only,
   not `Rounded` (BTN-F24). Intended visual difference?
3. **Emoji cache thrash** — should the staging cache keep a small set of recent
   sizes rather than a single last-size, given mixed icon sizes in a grid?

---

## 20. Build & run

- Build: `MSBuild SimonSays.vcxproj /p:Configuration={Debug|Release} /p:Platform=Win32`
  (Win32 is the default platform; `x64` remains supported).
- Verify against `Release\SimonSays.exe`.
- The control links `d2d1.lib`, `dwrite.lib`, `msimg32.lib`, `windowscodecs.lib`
  via `#pragma comment` in [`src/SSButton.cpp`](../../src/SSButton.cpp); both
  source files are already registered in `SimonSays.vcxproj(.filters)`.

---

*End of BTN-SPEC.*
