/*
   SSButton.h: SSButton custom owner-drawn button class header file.

   Copyright 2026 Juan Rey Saura

   This file is part of SimonSays – Simply Speak (Text-to-Speech Utility).

   This software is a copyrighted work licensed under the Open Software License version 3.0
   Please consult the file "LICENSE" for details.
*/
#ifndef SSButton_h
#define SSButton_h

#include "stdafx.h"
#include <atomic>
#include <mutex>

#define SSBUTTON_CLASS L"SSButton"
#define SSBUTTON_ICON_DEFAULT_SIZE 64
// Default cap (longest side, pixels) for decoding .png/.jpg icon files. Images
// larger than this are downscaled during decode (aspect preserved), bounding
// memory and guarding against decompression bombs. Runtime value lives in a
// module variable initialized from this define (see SSButton.cpp).
#define SSBUTTON_ICON_MAX_DECODE_SIZE 256

// Cap (characters) on the label a button carries. A button's text is a display
// artifact — no caller reads it back as data — but USER32 stores window text
// with a 16-bit length: CreateWindowEx returns NULL above 65,535 characters,
// and SetWindowText returns TRUE while storing nothing. Either way the button
// silently disappears.
// 1024 is far more than any button can render and leaves a wide margin under
// the API limit; it also bounds the DT_WORDBREAK measuring done on every
// paint. Text longer than this is clamped and given a trailing ellipsis.
#define SSBUTTON_MAX_TEXT_LENGTH 1024
// Dialog buttons start to dwell only this long after the dialog opens, so a
// dialog opening under the user's gaze cannot press its own button
// (BTN-F75; the message dialog of localization.spec.md LOC-F32 uses it too).
#define SSBUTTON_DIALOG_DWELL_ARM_MS 750

// Background source for the button surface
enum class SSButtonBackground
{
  Default,       // System COLOR_BTNFACE (GetSysColor)
  Color,         // Custom COLORREF supplied by caller
};

// Text color source
enum class SSButtonTextColor
{
  Default, // System COLOR_BTNTEXT
  Custom   // Custom COLORREF supplied by caller
};

// Border/frame style
enum class SSButtonBorderStyle
{
  Square,        // Raised/sunken rectangle via DrawEdge; flat 1-px rect when BS_FLAT is set
  Rounded,       // Rounded rectangle via RoundRect
};

// Optional icon rendered alongside the label
enum class SSButtonIconType
{
  None,         // Text only
  Emoji,        // Unicode emoji drawn with the Segoe UI Emoji font
  StandardIcon  // File-based icon: .ico via HICON/DrawIconEx; .png/.jpg via WIC/AlphaBlend
};

// Where the icon is placed relative to the label.
// Left/Right are interpreted in client coordinates; with WS_EX_LAYOUTRTL on
// the window GDI mirrors the DC, so logical Left renders visually on the right.
enum class SSButtonIconPosition
{
  Left,    // Icon to the left of text (default)
  Right,   // Icon to the right of text
  Top,     // Icon above text
  Bottom,  // Icon below text
  Center   // Icon centered in the button; the label is not drawn (icon-only)
};

// Full configuration bundle; all fields have safe defaults
struct SSButtonConfig
{
  // Background
  SSButtonBackground bgType = SSButtonBackground::Default;
  COLORREF           bgColor = CLR_NONE; // used when bgType == Color

  // Text color
  SSButtonTextColor textColorType = SSButtonTextColor::Default;
  COLORREF          textColor = RGB( 0, 0, 0 );

  // Border
  SSButtonBorderStyle borderStyle = SSButtonBorderStyle::Square;
  int                 cornerRadius = 6; // pixels, used when borderStyle == Rounded
  int                 borderWidth = 2; // thickness of the border 0, 1 or 2 looks good depending on the button size

  // Icon
  SSButtonIconType     iconType     = SSButtonIconType::None;
  SSButtonIconPosition iconPosition = SSButtonIconPosition::Left;
  std::wstring         emoji;               // used when iconType == Emoji
  std::wstring         iconFileFullPath;    // used when iconType == StandardIcon (.ico, .png, .jpg, .jpeg)
  int                  iconSize     = 0;    // square pixel size; 0 == auto-fit content height
  int                  iconPadding  = 2;    // space between the border and the icon, and again between the icon and the text, in pixels
};

// How the dwell-click is driven. Resolved at runtime from the user's selection
// (SSDwellModeSelection) plus, in later phases, the automatic detector.
enum class SSDwellMode
{
  Off,           // no dwell; the user activates by other means
  MouseDwell,    // dwell follows the Windows cursor (tool moves the cursor, or real mouse)
  HidDwell,      // dwell follows gaze read directly from the HID device (two-step modes)
  ExternalClick, // a tool already issues real clicks on our buttons; dwell stays out of the way
};

// User-facing dwell selection. Auto delegates to the detector (later phases);
// in Phase A, Auto resolves to the last detected mode (default Off).
enum class SSDwellModeSelection
{
  Auto,
  ForceOff,
  ForceMouseDwell,
  ForceHidDwell,
};

// Application-wide gaze/dwell-click configuration (process-wide singleton).
//
// Dwell-click lets a user activate a button by holding the tracking point
// (mouse cursor today, raw HID gaze later) still over it for a configurable
// time, instead of physically clicking. It works with any eye-tracking
// software that moves the Windows cursor — Irisbond EasyClick, Tobii Dynavox
// TD Control, Windows Eye Control, OptiKey, etc. — and needs no tracker SDK
// or device handle for cursor modes.
//
// Thread-safe: numeric values are atomics and the color is mutex-guarded, so
// the (future) detector thread and the UI thread can read/write concurrently.
// Change values at runtime and every SSButton picks them up on its next dwell
// evaluation — no button recreation needed.
class SSDwellConfig
{
public:
  static SSDwellConfig & Instance();

  // --- Tuning ---------------------------------------------------------------
  void SetDwellTimeMs( UINT ms )       { m_dwellTimeMs.store( ms ); }
  UINT GetDwellTimeMs() const          { return m_dwellTimeMs.load(); }

  // REQ-F95: how far the point must move from where a dwell fired before
  // dwell can start again.
  void SetToleranceRadius( UINT px )   { m_toleranceRadius.store( px ); }
  UINT GetToleranceRadius() const      { return m_toleranceRadius.load(); }

  void SetCooldownMs( UINT ms )        { m_cooldownMs.store( ms ); }
  UINT GetCooldownMs() const           { return m_cooldownMs.load(); }

  // REQ-F104: the pointer must rest on a button this long before the dwell
  // progress starts; 0 = start at once.
  void SetLockOnMs( UINT ms )          { m_lockOnMs.store( ms ); }
  UINT GetLockOnMs() const             { return m_lockOnMs.load(); }

  // REQ-F15: how long the point may be off a button before its dwell is
  // cancelled (0 = at once). With no point at all, the blink gap applies.
  void SetLeaveGraceMs( UINT ms )      { m_leaveGraceMs.store( ms ); }
  UINT GetLeaveGraceMs() const         { return m_leaveGraceMs.load(); }

  // REQ-F15: how far outside a button's edge the point still counts as on
  // the button while its dwell is in progress (0 = no margin).
  void SetMarginPx( UINT px )          { m_marginPx.store( px ); }
  UINT GetMarginPx() const             { return m_marginPx.load(); }

  void     SetProgressColor( COLORREF c );
  COLORREF GetProgressColor() const;

  // REQ-F95: after a dwell activation, dwell stays blocked until the pointer
  // or gaze moves away from where it fired. Physical clicks are unaffected.
  void SetRearmOnLeave( bool on ) { m_rearmOnLeave.store( on ); }
  bool GetRearmOnLeave() const    { return m_rearmOnLeave.load(); }

  // --- Mode -----------------------------------------------------------------
  void                 SetModeSelection( SSDwellModeSelection sel ) { m_modeSelection.store( (int) sel ); }
  SSDwellModeSelection GetModeSelection() const                    { return (SSDwellModeSelection) m_modeSelection.load(); }

  // Auto path: record the mode chosen by the detector / calibration probes.
  void        ApplyDetectedMode( SSDwellMode mode ) { m_detectedMode.store( (int) mode ); }
  SSDwellMode GetDetectedMode() const               { return (SSDwellMode) m_detectedMode.load(); }

  // The mode actually in effect now, resolving the selection against the
  // detected mode. SSButton uses this to decide whether and how to dwell.
  SSDwellMode GetActiveMode() const;
  bool        IsDwellActive() const; // GetActiveMode() is MouseDwell or HidDwell
  // HidDwell never falls back to the cursor, forced or Auto: a blink, a glance
  // away or a switched-off tracker must not turn into dwell under a resting
  // cursor (dwell.spec.md §8.3; the forced-HID fallback was removed 2026-10-25).

private:
  SSDwellConfig() = default;
  SSDwellConfig( const SSDwellConfig & ) = delete;
  SSDwellConfig & operator=( const SSDwellConfig & ) = delete;

  std::atomic<UINT> m_dwellTimeMs{ 500 };
  std::atomic<UINT> m_toleranceRadius{ 35 }; // matches DWELL_DEFAULT_TOLERANCE_PX
  std::atomic<UINT> m_cooldownMs{ 300 };
  std::atomic<UINT> m_lockOnMs{ 250 }; // matches DWELL_DEFAULT_LOCKON_MS
  std::atomic<UINT> m_leaveGraceMs{ 150 }; // matches DWELL_DEFAULT_LEAVE_GRACE_MS
  std::atomic<UINT> m_marginPx{ 10 }; // matches DWELL_DEFAULT_MARGIN_PX
  std::atomic<bool> m_rearmOnLeave{ true };
  std::atomic<int>  m_modeSelection{ (int) SSDwellModeSelection::Auto };
  std::atomic<int>  m_detectedMode{ (int) SSDwellMode::Off };

  mutable std::mutex m_mutex;
  COLORREF m_progressColor = RGB( 0, 120, 215 );
};

// Records how an SSButton was most recently activated, so callers (e.g. the
// dwell detection probes) can tell a gaze dwell apart from a physical click.
enum class SSButtonActivation
{
  None,
  Mouse,
  Keyboard,
  Dwell,
};

// What follows a dwell activation while the tracking point stays on the
// button (dwell.spec.md REQ-F106, REQ-F107). Physical clicks and the keyboard
// always activate once.
enum class SSButtonDwellRepeat
{
  Once,            // the default: fires once, then "move away to re-arm" (REQ-F95)
  RepeatWhileHeld, // fires again at an interval until the point leaves the button
  SecondStage,     // a further dwell on the button raises SSBN_DWELLSECONDSTAGE, once
};

// Notification code (HIWORD of wParam) of the WM_COMMAND a SecondStage button
// sends to its parent when the second stage completes. BN_CLICKED was sent
// when the first stage completed.
#define SSBN_DWELLSECONDSTAGE 0x0D02

// Self-contained custom-drawn button.
// Wraps a Win32 HWND of the registered "SSButton" window class.
//
// Style flags honored on creation (read from the `style`/`exStyle` arguments
// to Create() and from later WM_STYLECHANGED notifications):
//   WS_TABSTOP, WS_VISIBLE, WS_CHILD, BS_PUSHBUTTON, BS_MULTILINE, BS_FLAT,
//   BS_LEFT, BS_RIGHT, BS_CENTER       — horizontal text alignment
//   BS_TOP,  BS_BOTTOM, BS_VCENTER     — vertical text alignment (single AND multi-line)
//   WS_EX_LAYOUTRTL, WS_EX_RTLREADING  — right-to-left layout (GDI auto-mirrors)
// Defaults when no horizontal/vertical alignment flag is set: centered both axes.
class SSButton
{
public:
  SSButton();
  virtual ~SSButton(); // BTN-F83: subclasses such as SSCheckbox are deleted through SSButton

  // Moveable but not copyable: the HWND is unique and GWLP_USERDATA must track the live address.
  SSButton( SSButton && other ) noexcept;
  SSButton & operator=( SSButton && ) = delete;
  SSButton( const SSButton & ) = delete;
  SSButton & operator=( const SSButton & ) = delete;

  // Creates the underlying HWND and returns it (nullptr on failure).
  // The SSButton instance must outlive the parent window.
  HWND Create( HWND hwndParent, HINSTANCE hInstance, int id,
    const std::wstring & text,
    int x, int y, int w, int h,
    DWORD style, DWORD exStyle = 0,
    const SSButtonConfig & config = {} );

  const SSButtonConfig & GetConfig() const { return m_config; }
  // Updates the visual configuration and repaints.
  void SetConfig( const SSButtonConfig & config );

  void SetColors( COLORREF backgroundColor, COLORREF textColor = CLR_NONE, COLORREF hoverColor = CLR_NONE, COLORREF pressedColor = CLR_NONE, COLORREF disabledColor = CLR_NONE ); // textColor is only used when textColorType == Custom; pass CLR_NONE to keep existing
  void SetSystemColors( bool includeTextColor = false ); // resets to system colors; includeTextColor also resets text color to COLOR_BTNTEXT

  // Icon setters for common cases; each updates the config and repaints.
  void SetIcon( const std::wstring & iconFileFullPath, int iconSize = 0, bool updateIconPosition = false, SSButtonIconPosition iconPosition = SSButtonIconPosition::Left ); // updates config.iconType to StandardIcon
  void SetEmoji( const std::wstring & emoji, int iconSize = 0, bool updateIconPosition = false, SSButtonIconPosition iconPosition = SSButtonIconPosition::Left );           // updates config.iconType to Emoji
  void NoIcon();

  // Border setters; each updates the config and repaints.
  void SetCornerRadius( int radius ); // updates config.cornerRadius and config.borderStyle; radius <= 0 → Square
  void SetBorderWidth( int width );   // updates config.borderWidth; width is clamped to [0,2]
  void SetSquared() { SetCornerRadius( 0 ); } // convenience for Square border style

  // Dwell-click per-instance opt-out. When the app-wide SSDwellConfig is
  // enabled, every SSButton dwells unless this is set to false (do so on
  // destructive actions). Has no effect while the global switch is off.
  void SetDwellEnabled( bool enabled );
  bool IsDwellEnabled() const { return m_dwellEnabled; }

  // How the button was last activated (Mouse / Keyboard / Dwell). Used by the
  // dwell detection probes to distinguish a gaze dwell from a physical click.
  SSButtonActivation GetLastActivation() const { return m_lastActivation; }

  // REQ-F106 / REQ-F107 (BTN-F82): what follows a dwell activation while the
  // tracking point stays on this button. `timeMs` is the interval between
  // repeats, or the further dwell of the second stage; 0 means Once.
  void SetDwellRepeat( SSButtonDwellRepeat policy, UINT timeMs );
  SSButtonDwellRepeat GetDwellRepeat() const { return m_dwellRepeat; }
  // REQ-F108 (BTN-F82): this button's own dwell time; 0 (the default) uses
  // the process-wide one of SSDwellConfig.
  void SetDwellTimeMs( UINT ms ) { m_dwellOwnTimeMs = ms; }
  UINT GetDwellTimeMs() const { return m_dwellOwnTimeMs; }

  // Drives gaze dwell onto whichever SSButton sits under the given screen point.
  // Needed for HID modes, where the OS cursor (and thus WM_MOUSEMOVE) does not
  // move, so an external poller must arm the button. Arms the button's dwell;
  // its own timer then advances and fires. No-op if the point isn't over an
  // SSButton. Returns true when an SSButton was found under the point.
  static bool RouteGaze( POINT screenPt );

  // REQ-F95 re-arm: feeds the current tracking point (virtual-desktop px), or
  // its absence, so a pending "move away to re-arm" block can clear even while
  // the pointer is over no button. Call on a steady tick while dwell is active.
  static void NoteTrackingPoint( bool hasPoint, POINT screenPt );

  // REQ-F103 (dwell spec) / BTN-F66: gaze hover. Highlights, with the hover
  // color, the SSButton under the current gaze point while dwell runs on gaze
  // (the cursor does not move there, so WM_MOUSEMOVE hover never shows). One
  // button at a time; a gap up to SSBUTTON_DWELL_GAP_MS (a blink) keeps the
  // highlight. Call on the gaze timer tick; ClearGazeHover when leaving gaze
  // dwell.
  static void UpdateGazeHover( bool hasPoint, POINT screenPt );
  static void ClearGazeHover();

  // BTN-F75: replaces every push button of a dialog (class "Button",
  // BS_PUSHBUTTON / BS_DEFPUSHBUTTON) with an SSButton that keeps its id,
  // rect, text, font, enabled/visible state and Tab position, so dwell can
  // press it. Dwell arms SSBUTTON_DIALOG_DWELL_ARM_MS after the call. The
  // dialog owns the buttons (freed on WM_NCDESTROY). Call first thing in
  // WM_INITDIALOG, before tooltips are attached or GetDlgItem handles kept.
  static void ConvertDialogPushButtons( HWND hDlg );

private:
  static SSButton * FromHwnd( HWND h );           // the SSButton behind an HWND, or nullptr
  static void SetGazeHovered( HWND h, bool on );  // set/clear + repaint when it changes

public:

  // Stores the font used to render the label (does NOT take ownership) and
  // notifies the HWND via WM_SETFONT so any subsequent WM_GETFONT also matches.
  void SetFont( HFONT hFont, bool redraw = true );

  // Wrappers around common Win32 calls so callers don't need a raw HWND.
  // Each is a no-op when the underlying HWND is null.
  void SetText( const std::wstring & text );
  // Draws `text` (in hFont when given, not owned) instead of the window text,
  // which stays the accessible name; an empty text draws the window text again
  // (BTN-F47).
  void SetDisplayText( const std::wstring & text, HFONT hFont = nullptr );
  const std::wstring & GetText() const { return m_text; }
  const wchar_t * GetTextCStr() const { return m_text.c_str(); }
  void SetStyle( DWORD style, bool reframe = true );  // overwrites GWL_STYLE; reframe issues SWP_FRAMECHANGED
  void updateRtlExStyle( bool isRtl ); // updates WS_EX_LAYOUTRTL and WS_EX_RTLREADING in GWL_EXSTYLE based on isRtl; issues SWP_FRAMECHANGED
  void SetPos( int x, int y, int w, int h, UINT swpFlags = SWP_NOZORDER | SWP_NOACTIVATE );
  void Invalidate( bool eraseBackground = true );
  void SetFocus();
  // BTN-F95: a mouse click neither activates the button's window nor takes
  // the keyboard focus; it still presses, captures and fires. Off by default.
  void SetNoActivate( bool noActivate ) { m_noActivate = noActivate; }
  void SetEnabled( bool enabled );
  bool IsEnabled() const;
  bool IsValid() const { return m_hwnd && ::IsWindow( m_hwnd ); }
  void Show( bool show = true );
  void Hide() { Show( false ); }
  void Destroy();
  bool GetWindowRect( RECT & rc ) const;

  // Registers the "SSButton" WNDCLASSEX once per process.
  // Called automatically by Create(); safe to call multiple times.
  static bool RegisterWindowClass( HINSTANCE hInstance );

  // Releases process-wide D2D/DWrite/GDI resources cached by the class.
  // Call once at app shutdown (after the last SSButton is destroyed).
  static void ReleaseSharedResources();

protected:
  // BTN-F83: hooks for a subclass (SSCheckbox). Each does nothing here, so a
  // plain SSButton behaves as before.
  // Called first for every message; return true (with `result`) to handle it.
  virtual bool HandleMessage( HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam, LRESULT & result );
  // Called for every activation (mouse, keyboard, dwell, BM_CLICK) just before
  // BN_CLICKED goes to the parent.
  virtual void OnBeforeClick() {}
  // Called while painting, after the background and border and before the
  // icon and label: may draw a mark and take its space from `contentRc`.
  virtual void PaintMark( HDC hdc, RECT & contentRc, bool isEnabled, COLORREF textColor ) {}
  // True: a dwell on this button always waits for the point to move away
  // before any button dwells again, whatever SSDwellConfig::GetRearmOnLeave
  // says (REQ-F95).
  virtual bool AlwaysRearm() const { return false; }
  HWND Hwnd() const { return m_hwnd; }
  // Activates as a click of the given source: OnBeforeClick, then BN_CLICKED.
  void Activate( SSButtonActivation source ) { m_lastActivation = source; if( m_hwnd ) FireClick( m_hwnd ); }

private:
  static LRESULT CALLBACK WindowProc( HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam );

  void Paint( HWND hwnd );
  void FireClick( HWND hwnd );
  COLORREF ResolvedTextColor( bool isEnabled ) const;
  COLORREF ResolvedBgColor( bool isEnabled ) const;
  void ReleaseIcon(); // releases both the HICON and the WIC-decoded image bitmap
  // Loads a StandardIcon file, routing by extension: .png/.jpg/.jpeg → WIC
  // decode into m_hImage; anything else → LoadImage(.ico) into m_hIcon.
  void LoadIconFile( const std::wstring & iconFileFullPath, int iconSize );

  // Dwell-click helpers (see SSDwellConfig). All are no-ops without a HWND.
  void OnDwellMouseMove( POINT pt ); // WM_MOUSEMOVE: start/continue/reset fixation
  void StartDwell();                 // begins a fixation; starts the timer
  void CancelDwell();                // stops the timer and clears any progress
  void UpdateDwell();                // WM_TIMER tick: advance progress, fire on completion
  bool DwellActive() const { return m_dwellTimerId != 0; }
  RECT DwellProgressRect( const RECT & client ) const; // bottom-edge bar inside the border; top edge for a second stage
  void EndHeldDwell();               // REQ-F106/F107: the repeats or the second stage are over
  void UpdateMouseHold();            // BTN-F67: hold-timer tick
  void EndMouseHold();               // BTN-F67: stops the hold timer
  void BeginPress();                 // BTN-F61 / BTN-F96: a left button, finger or pen goes down
  void EndPress( bool inside );      // BTN-F61 / BTN-F96: it comes up; inside = on the button
  // Current tracking point in this button's client coordinates, from the gaze
  // provider chain per the active dwell mode. Returns false when unavailable.
  bool GetTrackingPoint( POINT & clientPt ) const;
  // REQ-F15: an off-button point within the margin (MarginPx) of rc (client
  // coordinates) and not on another dwell-enabled SSButton counts as on it.
  bool InDwellMargin( POINT clientPt, const RECT & rc ) const;
  // REQ-F12 / REQ-F15: stop the dwell clock while the point is away; on
  // return, move the start forward by the time away.
  void PauseDwell();
  void ResumeDwell();

  // Every member below must also be moved in SSButton( SSButton && ) (BTN-F03).
  HWND           m_hwnd = nullptr;
  HFONT          m_hExternalFont = nullptr; // not owned, set via WM_SETFONT or SetFont(); may be null
  HICON          m_hIcon = nullptr;         // loaded .ico (StandardIcon)
  HBITMAP        m_hImage = nullptr;        // WIC-decoded .png/.jpg as premultiplied 32-bpp DIB (StandardIcon)
  SIZE           m_imageSize = { 0, 0 };    // pixel size of m_hImage (source rect for AlphaBlend)
  SSButtonConfig m_config;
  DWORD          m_style = 0;
  DWORD          m_exStyle = 0;

  std::wstring m_text; // cached text for quick access in Paint; kept in sync with the HWND text via WM_SETTEXT
  std::wstring m_displayText;        // drawn instead of m_text when not empty (BTN-F47)
  HFONT        m_hDisplayFont = nullptr; // not owned; font for m_displayText, may be null

  bool m_pressed = false;
  bool m_hovered = false;
  bool m_gazeHovered = false; // BTN-F66: under the gaze point (set only by UpdateGazeHover)
  bool m_focused = false;
  bool m_trackMouse = false;
  bool m_keyDown = false; // space/enter held
  bool m_noActivate = false; // BTN-F95: a click leaves activation and focus alone

  // Dwell-click state (gaze activation). See SSDwellConfig.
  bool     m_dwellEnabled       = true;     // per-instance opt-in (gated by the global switch)
  bool     m_dwellAwaitMove     = false;    // armed under a still cursor: wait until it moves (BTN-F75)
  POINT    m_dwellArmPoint      = {};       // screen cursor position when dwell was armed
  UINT_PTR m_dwellTimerId       = 0;        // non-zero while a fixation is in progress
  DWORD    m_dwellStartTick     = 0;        // GetTickCount when the current fixation began
  DWORD    m_dwellLastPointTick = 0;        // last tick a tracking point was on the button (REQ-F15)
  DWORD    m_dwellLastAnyPointTick = 0;     // last tick any tracking point was available (blink gap)
  bool     m_dwellPaused        = false;    // point off the button (beyond its margin) or missing (REQ-F12, REQ-F15)
  DWORD    m_dwellPausedSinceTick = 0;      // GetTickCount when the pause began
  UINT     m_dwellFireGeneration = 0;       // s_fireGeneration when this dwell started (REQ-F111)
  DWORD    m_dwellCooldownUntil = 0;        // ignore dwell until this tick (post-activation dead time)
  float    m_dwellProgress      = 0.0f;     // 0..1 completion, drives the progress bar
  SSButtonDwellRepeat m_dwellRepeat = SSButtonDwellRepeat::Once; // REQ-F106 / REQ-F107
  UINT     m_dwellRepeatMs      = 0;        // repeat interval, or the second stage's further dwell
  UINT     m_dwellOwnTimeMs     = 0;        // REQ-F108: 0 = the process-wide dwell time
  bool     m_dwellHeld          = false;    // fired by dwell and still held: repeating, or in the second stage
  DWORD    m_dwellHeldStartTick = 0;        // start of the current repeat interval or of the second stage
  POINT    m_dwellHeldPoint     = { 0, 0 }; // last tracking point on the button while held (client px)
  // BTN-F67: a left-button press held on a repeat or second-stage button.
  bool     m_mouseHold          = false;    // the hold timer runs
  DWORD    m_mouseHoldStartTick = 0;        // start of the current interval or of the second stage's wait
  bool     m_mouseHoldFired     = false;    // the hold fired: the release fires nothing more
  // BTN-F96: a finger or pen pressing a repeat or second-stage button.
  bool     m_pointerDown        = false;    // its press is on: its messages are handled here
  UINT32   m_pointerId          = 0;        // which pointer
  POINT    m_pointerPt          = { 0, 0 }; // where it is (screen px); read by the hold instead of the cursor
  SSButtonActivation m_lastActivation = SSButtonActivation::None; // source of the last FireClick

  COLORREF m_backgroundColor = RGB( 240, 240, 240 ); // Default COLOR_BTNFACE or custom when bgType == Color
  COLORREF m_hoverColor = CLR_NONE;    // derived from m_backgroundColor or custom; used when bgType == Color and hovered
  COLORREF m_pressedColor = CLR_NONE;  // derived from m_backgroundColor or custom; used when bgType == Color and pressed
  COLORREF m_disabledColor = CLR_NONE; // derived from m_backgroundColor or custom; used when bgType == Color and !isEnabled

  COLORREF m_textColor = CLR_NONE;     // used to optimize text color calculation when textColorType == Custom

  COLORREF m_highlightBorderColor = RGB( 255, 255, 255 );  // Default COLOR_BTNHIGHLIGHT or background with brightness factor 1.40 to 1.50
  COLORREF m_lightBorderColor = RGB( 227, 227, 227 );      // Default COLOR_3DLIGHT or background with brightness factor 1.15 to 1.20
  COLORREF m_shadowBorderColor = RGB( 160, 160, 160 );     // Default COLOR_BTNSHADOW or background with brightness factor 0.70 to 0.80
  COLORREF m_darkShadowBorderColor = RGB( 105, 105, 105 ); // Default COLOR_3DDKSHADOW or background with brightness factor 0.50 to 0.60
};

#endif // SSButton_h
