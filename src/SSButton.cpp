/*
   SSButton.cpp: SSButton custom owner-drawn button class source file.

   Copyright 2026 Juan Rey Saura

   This file is part of SimonSays – Simply Speak (Text-to-Speech Utility).

   This software is a copyrighted work licensed under the Open Software License version 3.0
   Please consult the file "LICENSE" for details.
*/
#include "SSButton.h"
#include "GazeProviderChain.h"
#include <windowsx.h> // GET_X_LPARAM / GET_Y_LPARAM
#include <d2d1_1.h>   // pulls in d2d1.h; ID2D1Factory1 + ID2D1DeviceContext
#include <dwrite.h>
#include <wincodec.h> // WIC: .png/.jpg icon decoding
#include <commctrl.h> // SetWindowSubclass (BTN-F75 dialog button owner)
#include <memory>
#include <vector>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "msimg32.lib") // AlphaBlend
#pragma comment(lib, "windowscodecs.lib") // WIC

// Dwell-click tuning (see SSDwellConfig). The timer id is fixed because each
// SSButton runs at most one dwell timer at a time on its own HWND.
#define SSBUTTON_DWELL_TIMER_ID  0xD3E11u
#define SSBUTTON_DWELL_INTERVAL  33   // timer period in ms (~30 fps progress updates)
#define SSBUTTON_DWELL_BAR_HEIGHT 4   // progress-bar thickness in pixels
#define SSBUTTON_DWELL_GAP_MS    500  // tracking-point gap (blink) a dwell survives; longer cancels it
#define SSBUTTON_HOLD_TIMER_ID   0xD3E12u // BTN-F67: a held left-button press, its own timer

// REQ-F95 "move away to re-arm": after a dwell fires, no SSButton may start a
// dwell until a tracking point is seen farther than the tolerance radius from
// where it fired (or gaze has been absent past the gap). Process-wide, not per
// button, so keys rebuilt under a resting pointer stay blocked too. UI thread only.
namespace
{
  bool  s_rearmPending = false;
  bool  s_rearmForced = false;    // BTN-F83: set by a button whose AlwaysRearm() holds, with the setting off
  POINT s_rearmAnchor = { 0, 0 }; // virtual-desktop px of the dwell activation
  DWORD s_rearmLastPointTick = 0;
  // REQ-F111: raised by every dwell fire; a dwell started before the last
  // fire cancels itself, so a press never brings a neighbour's dwell with it.
  UINT  s_fireGeneration = 0;

  // Observes a tracking point; returns true while it must still block dwell.
  bool RearmBlocks( POINT screenPt )
  {
    if( !s_rearmPending ) return false;
    if( !SSDwellConfig::Instance().GetRearmOnLeave() && !s_rearmForced ) { s_rearmPending = false; return false; }
    s_rearmLastPointTick = GetTickCount();
    const long tol = (long) SSDwellConfig::Instance().GetToleranceRadius();
    const long dx = screenPt.x - s_rearmAnchor.x;
    const long dy = screenPt.y - s_rearmAnchor.y;
    if( dx * dx + dy * dy > tol * tol ) { s_rearmPending = false; return false; }
    return true;
  }
}

SSDwellConfig & SSDwellConfig::Instance()
{
  static SSDwellConfig s_cfg;
  return s_cfg;
}

void SSDwellConfig::SetProgressColor( COLORREF c )
{
  std::lock_guard<std::mutex> lock( m_mutex );
  m_progressColor = c;
}

COLORREF SSDwellConfig::GetProgressColor() const
{
  std::lock_guard<std::mutex> lock( m_mutex );
  return m_progressColor;
}

SSDwellMode SSDwellConfig::GetActiveMode() const
{
  switch( (SSDwellModeSelection) m_modeSelection.load() )
  {
    case SSDwellModeSelection::ForceOff:        return SSDwellMode::Off;
    case SSDwellModeSelection::ForceMouseDwell: return SSDwellMode::MouseDwell;
    case SSDwellModeSelection::ForceHidDwell:   return SSDwellMode::HidDwell;
    case SSDwellModeSelection::Auto:
    default:                                    return (SSDwellMode) m_detectedMode.load();
  }
}

bool SSDwellConfig::IsDwellActive() const
{
  SSDwellMode m = GetActiveMode();
  return m == SSDwellMode::MouseDwell || m == SSDwellMode::HidDwell;
}

// Clamp-adjusted brightness: delta > 0 = lighter, delta < 0 = darker
static COLORREF AdjustBrightnessDelta( COLORREF c, int delta )
{
  int r = min( 255, max( 0, (int) GetRValue( c ) + delta ) );
  int g = min( 255, max( 0, (int) GetGValue( c ) + delta ) );
  int b = min( 255, max( 0, (int) GetBValue( c ) + delta ) );
  return RGB( r, g, b );
}

// Adjusts brightness by multiplying each channel by factor, then clamping to [0,255].
static COLORREF AdjustBrightnessFactor( COLORREF base, float factor )
{
  BYTE r = GetRValue( base );
  BYTE g = GetGValue( base );
  BYTE b = GetBValue( base );

  return RGB(
    (BYTE) std::min<float>( 255, (float) r * factor ),
    (BYTE) std::min<float>( 255, (float) g * factor ),
    (BYTE) std::min<float>( 255, (float) b * factor )
  );
}

// Resolves the label's horizontal (DT_LEFT/CENTER/RIGHT) and vertical
// (DT_TOP/VCENTER/BOTTOM) alignment. An explicit BS_* bit pins the label to
// that edge; an axis left unspecified centers — and because the label is drawn
// in the content rect that already has the icon area removed, "centered" means
// centered within the space left over by the icon (the whole interior when
// there is no icon). This centered default is the built-in smart layout.
static void ResolveLabelAlignment( DWORD style, UINT & hDt, UINT & vDt )
{
  switch( style & ( BS_LEFT | BS_RIGHT ) )
  {
    case BS_LEFT:    hDt = DT_LEFT;   break;
    case BS_RIGHT:   hDt = DT_RIGHT;  break;
    case BS_CENTER:                          // both bits: explicit center
    default:         hDt = DT_CENTER; break; // unspecified: centered in leftover area
  }

  switch( style & ( BS_TOP | BS_BOTTOM ) )
  {
    case BS_TOP:     vDt = DT_TOP;     break;
    case BS_BOTTOM:  vDt = DT_BOTTOM;  break;
    case BS_VCENTER:                          // both bits: explicit middle
    default:         vDt = DT_VCENTER; break; // unspecified: centered in leftover area
  }
}

// Carves an icon area out of contentRc (in/out) at the requested edge and
// shrinks contentRc to the remaining label area. iconSize is the square
// pixel size; padding is the gap between the border and the icon and again
// between the icon and the label (BTN-F30). The auto-size already leaves
// 2 x padding for these two gaps.
static void LayoutIconArea( SSButtonIconPosition pos, int iconSize, int padding,
  RECT & contentRc, RECT & iconRc )
{
  iconRc = contentRc;
  switch( pos )
  {
    case SSButtonIconPosition::Left:
      iconRc.left = contentRc.left + padding;
      iconRc.right = iconRc.left + iconSize;
      contentRc.left = iconRc.right + padding;
      break;
    case SSButtonIconPosition::Right:
      iconRc.right = contentRc.right - padding;
      iconRc.left = iconRc.right - iconSize;
      contentRc.right = iconRc.left - padding;
      break;
    case SSButtonIconPosition::Top:
      iconRc.top = contentRc.top + padding;
      iconRc.bottom = iconRc.top + iconSize;
      contentRc.top = iconRc.bottom + padding;
      break;
    case SSButtonIconPosition::Bottom:
      iconRc.bottom = contentRc.bottom - padding;
      iconRc.top = iconRc.bottom - iconSize;
      contentRc.bottom = iconRc.top - padding;
      break;
    case SSButtonIconPosition::Center:
      // Icon centered in the full content area; no band carved out. The label
      // is suppressed by the caller, so contentRc is left unchanged.
      break;
  }
}

// -------------------------------------------------------------------------
// Color emoji rendering (process-wide cache)
// -------------------------------------------------------------------------
//
// Pipeline: ID2D1DCRenderTarget (PREMULTIPLIED + GRAYSCALE AA) bound to a
// 32-bpp top-down DIB section we own → AlphaBlend onto the caller's HDC.
//
// Three things must hold simultaneously for color glyphs (Segoe UI Emoji's
// COLR/CPAL tables) to render through DCRT:
//   1. ID2D1Factory1 (basic ID2D1Factory's DCRT does not honor color fonts).
//   2. PREMULTIPLIED alpha mode (IGNORE silently degrades to monochrome).
//   3. GRAYSCALE text AA mode (ClearType cannot composite color glyphs onto
//      a transparent target).

static bool s_classRegistered = false;

static ID2D1Factory1 * s_pD2DFactory = nullptr;
static IDWriteFactory * s_pDWriteFactory = nullptr;
static IDWriteTextFormat * s_pTextFmt = nullptr;  // device-independent
static float                 s_textFmtSize = 0.0f;
static ID2D1DCRenderTarget * s_pDCRT = nullptr;
static HDC                   s_emojiDC = nullptr;
static HBITMAP               s_emojiBmp = nullptr;
static HBITMAP               s_emojiOldBmp = nullptr;
static int                   s_emojiW = 0;
static int                   s_emojiH = 0;

static void ReleaseEmojiStaging()
{
  if( s_pDCRT ) { s_pDCRT->Release(); s_pDCRT = nullptr; }
  if( s_emojiDC )
  {
    if( s_emojiOldBmp ) SelectObject( s_emojiDC, s_emojiOldBmp );
    DeleteDC( s_emojiDC );
    s_emojiDC = nullptr;
    s_emojiOldBmp = nullptr;
  }
  if( s_emojiBmp ) { DeleteObject( s_emojiBmp ); s_emojiBmp = nullptr; }
  s_emojiW = s_emojiH = 0;
}

static bool EnsureEmojiStaging( int w, int h )
{
  if( w <= 0 || h <= 0 ) return false;
  if( s_pDCRT && s_emojiBmp && s_emojiW == w && s_emojiH == h ) return true;
  ReleaseEmojiStaging();

  if( !s_pD2DFactory )
    D2D1CreateFactory( D2D1_FACTORY_TYPE_SINGLE_THREADED, &s_pD2DFactory );
  if( !s_pDWriteFactory )
    DWriteCreateFactory( DWRITE_FACTORY_TYPE_SHARED, __uuidof( IDWriteFactory ),
      reinterpret_cast<IUnknown **>( &s_pDWriteFactory ) );
  if( !s_pD2DFactory || !s_pDWriteFactory ) return false;

  BITMAPINFO bmi = {};
  bmi.bmiHeader.biSize = sizeof( BITMAPINFOHEADER );
  bmi.bmiHeader.biWidth = w;
  bmi.bmiHeader.biHeight = -h; // top-down
  bmi.bmiHeader.biPlanes = 1;
  bmi.bmiHeader.biBitCount = 32;
  bmi.bmiHeader.biCompression = BI_RGB;
  void * pBits = nullptr;
  s_emojiBmp = CreateDIBSection( nullptr, &bmi, DIB_RGB_COLORS, &pBits, nullptr, 0 );
  if( !s_emojiBmp ) return false;

  s_emojiDC = CreateCompatibleDC( nullptr );
  if( !s_emojiDC ) { ReleaseEmojiStaging(); return false; }
  s_emojiOldBmp = (HBITMAP) SelectObject( s_emojiDC, s_emojiBmp );

  D2D1_RENDER_TARGET_PROPERTIES rtp = D2D1::RenderTargetProperties(
    D2D1_RENDER_TARGET_TYPE_DEFAULT,
    D2D1::PixelFormat( DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED ),
    96.0f, 96.0f ); // lock DPI: DIPs == pixels regardless of system scaling
  if( FAILED( s_pD2DFactory->CreateDCRenderTarget( &rtp, &s_pDCRT ) ) )
  {
    ReleaseEmojiStaging(); return false; // ← only releases staging, NOT the factories
  }
  s_pDCRT->SetTextAntialiasMode( D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE );

  s_emojiW = w;
  s_emojiH = h;
  return true;
}

// Renders emoji centered in emojiRc on hdc with color glyph support.
static void DrawEmoji( HDC hdc, const RECT & emojiRc, const std::wstring & emoji,
  int fontSize, bool isEnabled )
{
  const int w = emojiRc.right - emojiRc.left;
  const int h = emojiRc.bottom - emojiRc.top;
  if( w <= 0 || h <= 0 || emoji.empty() ) return;
  if( !EnsureEmojiStaging( w, h ) ) return;

  float fSize = (float) fontSize;
  if( !s_pTextFmt || s_textFmtSize != fSize )
  {
    if( s_pTextFmt ) { s_pTextFmt->Release(); s_pTextFmt = nullptr; }
    if( FAILED( s_pDWriteFactory->CreateTextFormat(
      L"Segoe UI Emoji", nullptr,
      DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
      fSize, L"en-us", &s_pTextFmt ) ) ) return;
    s_pTextFmt->SetTextAlignment( DWRITE_TEXT_ALIGNMENT_CENTER );
    s_pTextFmt->SetParagraphAlignment( DWRITE_PARAGRAPH_ALIGNMENT_CENTER );
    s_textFmtSize = fSize;
  }

  RECT bindRc = { 0, 0, w, h };
  if( FAILED( s_pDCRT->BindDC( s_emojiDC, &bindRc ) ) ) return;

  ID2D1SolidColorBrush * pBrush = nullptr;
  D2D1_COLOR_F fg = isEnabled ? D2D1::ColorF( D2D1::ColorF::Black )      // color glyphs override
    : D2D1::ColorF( 0.5f, 0.5f, 0.5f, 1.0f );  // grey monochrome fallback
  if( FAILED( s_pDCRT->CreateSolidColorBrush( fg, &pBrush ) ) ) return;

  s_pDCRT->BeginDraw();
  s_pDCRT->Clear( D2D1::ColorF( 0, 0, 0, 0 ) );

  // ENABLE_COLOR_FONT requires the ID2D1DeviceContext path. On Factory1 + Win 8.1+
  // the QI succeeds and color tables are honored.
  ID2D1DeviceContext * pDC = nullptr;
  D2D1_RECT_F layoutRc = D2D1::RectF( 0, 0, (float) w, (float) h );
  if( SUCCEEDED( s_pDCRT->QueryInterface( &pDC ) ) && pDC )
  {
    pDC->DrawText( emoji.c_str(), (UINT32) emoji.length(), s_pTextFmt,
      layoutRc, pBrush, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT );
    pDC->Release();
  }
  else
  {
    s_pDCRT->DrawText( emoji.c_str(), (UINT32) emoji.length(), s_pTextFmt,
      layoutRc, pBrush ); // pre-8.1 fallback: monochrome
  }

  HRESULT hr = s_pDCRT->EndDraw();
  pBrush->Release();

  if( FAILED( hr ) )
  {
    if( hr == D2DERR_RECREATE_TARGET ) ReleaseEmojiStaging();
    return;
  }

  GdiFlush();
  BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
  AlphaBlend( hdc, emojiRc.left, emojiRc.top, w, h, s_emojiDC, 0, 0, w, h, bf );
}

// -------------------------------------------------------------------------
// Image icon decoding (.png / .jpg via WIC)
// -------------------------------------------------------------------------
//
// A StandardIcon path ending in .png/.jpg/.jpeg is decoded ONCE (on SetConfig/
// SetIcon, never per paint) through the Windows Imaging Component into a
// premultiplied 32-bpp BGRA DIB section, then composited with AlphaBlend in
// Paint() — the same pattern as the emoji staging above. Decode size is capped
// at s_iconMaxDecodeSize on the longest side: dimensions are read from the
// header first (no pixel decode) and oversized images are downscaled by a WIC
// scaler DURING decode, so a decompression bomb never materializes at full
// resolution. Every HRESULT is checked; any failure degrades to "no icon".

// Runtime cap; default from SSBUTTON_ICON_MAX_DECODE_SIZE (SSButton.h).
static UINT s_iconMaxDecodeSize = SSBUTTON_ICON_MAX_DECODE_SIZE;

static IWICImagingFactory * s_pWICFactory = nullptr; // released in ReleaseSharedResources

// Case-insensitive suffix check. Local on purpose: SSButton must not depend
// on utils.h (layering, ssbutton.spec.md §7.3).
static bool PathEndsWithCI( const std::wstring & s, const wchar_t * suffix )
{
  const size_t n = wcslen( suffix );
  if( s.size() < n ) return false;
  return _wcsicmp( s.c_str() + ( s.size() - n ), suffix ) == 0;
}

// True when the path names a WIC-decoded image format (vs a classic .ico).
static bool IsWicImagePath( const std::wstring & path )
{
  return PathEndsWithCI( path, L".png" ) ||
    PathEndsWithCI( path, L".jpg" ) ||
    PathEndsWithCI( path, L".jpeg" );
}

// Decodes an image file into a premultiplied 32-bpp BGRA top-down DIB ready
// for AlphaBlend, capped to s_iconMaxDecodeSize (aspect preserved; small
// images are NOT upscaled). Returns nullptr on any failure; outSize receives
// the bitmap's pixel size on success. Requires COM (initialized on the UI
// thread at startup) — a failed factory creation degrades to no icon.
static HBITMAP LoadImageIconBitmap( const std::wstring & path, SIZE & outSize )
{
  outSize = { 0, 0 };

  if( !s_pWICFactory )
  {
    if( FAILED( CoCreateInstance( CLSID_WICImagingFactory, nullptr,
      CLSCTX_INPROC_SERVER, IID_PPV_ARGS( &s_pWICFactory ) ) ) )
      return nullptr;
  }

  IWICBitmapDecoder * pDecoder = nullptr;
  IWICBitmapFrameDecode * pFrame = nullptr;
  IWICBitmapScaler * pScaler = nullptr;
  IWICFormatConverter * pConverter = nullptr;
  HBITMAP hBmp = nullptr;

  do
  {
    if( FAILED( s_pWICFactory->CreateDecoderFromFilename( path.c_str(), nullptr,
      GENERIC_READ, WICDecodeMetadataCacheOnDemand, &pDecoder ) ) ) break;
    if( FAILED( pDecoder->GetFrame( 0, &pFrame ) ) ) break;

    // Header-only size read (no pixel decode yet) drives the cap decision.
    UINT srcW = 0, srcH = 0;
    if( FAILED( pFrame->GetSize( &srcW, &srcH ) ) || srcW == 0 || srcH == 0 ) break;

    UINT dstW = srcW, dstH = srcH;
    const UINT longSide = max( srcW, srcH );
    if( longSide > s_iconMaxDecodeSize )
    {
      dstW = (UINT) max( 1, MulDiv( (int) srcW, (int) s_iconMaxDecodeSize, (int) longSide ) );
      dstH = (UINT) max( 1, MulDiv( (int) srcH, (int) s_iconMaxDecodeSize, (int) longSide ) );
    }

    IWICBitmapSource * pSource = pFrame;
    if( dstW != srcW || dstH != srcH )
    {
      if( FAILED( s_pWICFactory->CreateBitmapScaler( &pScaler ) ) ) break;
      if( FAILED( pScaler->Initialize( pFrame, dstW, dstH,
        WICBitmapInterpolationModeFant ) ) ) break;
      pSource = pScaler;
    }

    // 32bppPBGRA == premultiplied BGRA, exactly what AlphaBlend(AC_SRC_ALPHA)
    // expects; opaque formats (.jpg) convert with alpha = 255.
    if( FAILED( s_pWICFactory->CreateFormatConverter( &pConverter ) ) ) break;
    if( FAILED( pConverter->Initialize( pSource, GUID_WICPixelFormat32bppPBGRA,
      WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom ) ) ) break;

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof( BITMAPINFOHEADER );
    bmi.bmiHeader.biWidth = (LONG) dstW;
    bmi.bmiHeader.biHeight = -(LONG) dstH; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void * pBits = nullptr;
    hBmp = CreateDIBSection( nullptr, &bmi, DIB_RGB_COLORS, &pBits, nullptr, 0 );
    if( !hBmp || !pBits ) { if( hBmp ) { DeleteObject( hBmp ); hBmp = nullptr; } break; }

    const UINT stride = dstW * 4;
    if( FAILED( pConverter->CopyPixels( nullptr, stride, stride * dstH, (BYTE *) pBits ) ) )
    {
      DeleteObject( hBmp ); hBmp = nullptr; break;
    }

    outSize.cx = (LONG) dstW;
    outSize.cy = (LONG) dstH;
  } while( false );

  if( pConverter ) pConverter->Release();
  if( pScaler ) pScaler->Release();
  if( pFrame ) pFrame->Release();
  if( pDecoder ) pDecoder->Release();
  return hBmp;
}

// -------------------------------------------------------------------------
// Construction / destruction
// -------------------------------------------------------------------------

SSButton::SSButton() {}

SSButton::SSButton( SSButton && other ) noexcept
  : m_hwnd( other.m_hwnd ),
  m_hExternalFont( other.m_hExternalFont ),
  m_config( std::move( other.m_config ) ),
  m_style( other.m_style ),
  m_exStyle( other.m_exStyle ),
  m_pressed( other.m_pressed ),
  m_hovered( other.m_hovered ),
  m_gazeHovered( other.m_gazeHovered ),
  m_focused( other.m_focused ),
  m_trackMouse( other.m_trackMouse ),
  m_keyDown( other.m_keyDown ),
  m_dwellEnabled( other.m_dwellEnabled ),
  m_dwellAwaitMove( other.m_dwellAwaitMove ),
  m_dwellArmPoint( other.m_dwellArmPoint ),
  m_dwellTimerId( other.m_dwellTimerId ),
  m_dwellStartTick( other.m_dwellStartTick ),
  m_dwellLastPointTick( other.m_dwellLastPointTick ),
  m_dwellLastAnyPointTick( other.m_dwellLastAnyPointTick ),
  m_dwellPaused( other.m_dwellPaused ),
  m_dwellPausedSinceTick( other.m_dwellPausedSinceTick ),
  m_dwellFireGeneration( other.m_dwellFireGeneration ),
  m_dwellCooldownUntil( other.m_dwellCooldownUntil ),
  m_dwellProgress( other.m_dwellProgress ),
  m_dwellRepeat( other.m_dwellRepeat ),
  m_dwellRepeatMs( other.m_dwellRepeatMs ),
  m_dwellOwnTimeMs( other.m_dwellOwnTimeMs ),
  m_dwellHeld( other.m_dwellHeld ),
  m_dwellHeldStartTick( other.m_dwellHeldStartTick ),
  m_dwellHeldPoint( other.m_dwellHeldPoint ),
  m_mouseHold( other.m_mouseHold ),
  m_mouseHoldStartTick( other.m_mouseHoldStartTick ),
  m_mouseHoldFired( other.m_mouseHoldFired ),
  m_pointerDown( other.m_pointerDown ),
  m_pointerId( other.m_pointerId ),
  m_pointerPt( other.m_pointerPt ),
  m_lastActivation( other.m_lastActivation ),
  m_hIcon( other.m_hIcon ),
  m_hImage( other.m_hImage ),
  m_imageSize( other.m_imageSize ),
  m_backgroundColor( other.m_backgroundColor ),
  m_hoverColor( other.m_hoverColor ),
  m_pressedColor( other.m_pressedColor ),
  m_disabledColor( other.m_disabledColor ),
  m_textColor( other.m_textColor ),
  m_highlightBorderColor( other.m_highlightBorderColor ),
  m_lightBorderColor( other.m_lightBorderColor ),
  m_shadowBorderColor( other.m_shadowBorderColor ),
  m_darkShadowBorderColor( other.m_darkShadowBorderColor ),
  m_text( std::move( other.m_text ) ),
  m_displayText( std::move( other.m_displayText ) ),
  m_hDisplayFont( other.m_hDisplayFont )
{
  other.m_hwnd = nullptr; // prevent moved-from destructor from destroying the HWND
  other.m_hExternalFont = nullptr;
  other.m_hIcon = nullptr;
  other.m_hImage = nullptr; // ownership moved; moved-from ReleaseIcon must not delete it
  other.m_imageSize = { 0, 0 };
  if( m_hwnd )
    SetWindowLongPtr( m_hwnd, GWLP_USERDATA, (LONG_PTR) this ); // re-point to new address
}

SSButton::~SSButton()
{
  if( m_hwnd && IsWindow( m_hwnd ) )
    DestroyWindow( m_hwnd );
  ReleaseIcon();
}

void SSButton::ReleaseIcon()
{
  if( m_hIcon ) { DestroyIcon( m_hIcon ); m_hIcon = nullptr; }
  if( m_hImage ) { DeleteObject( m_hImage ); m_hImage = nullptr; }
  m_imageSize = { 0, 0 };
}

void SSButton::LoadIconFile( const std::wstring & iconFileFullPath, int iconSize )
{
  if( IsWicImagePath( iconFileFullPath ) )
  {
    // Decoded once here (size-capped, premultiplied); drawn via AlphaBlend in
    // Paint(), scaled to the icon area. nullptr on failure → no icon, no crash.
    m_hImage = LoadImageIconBitmap( iconFileFullPath, m_imageSize );
  }
  else
  {
    int sz = ( iconSize > 0 ) ? iconSize : SSBUTTON_ICON_DEFAULT_SIZE;
    m_hIcon = (HICON) LoadImage( nullptr, iconFileFullPath.c_str(), IMAGE_ICON,
      sz, sz, LR_LOADFROMFILE | LR_DEFAULTCOLOR );
  }
}

// -------------------------------------------------------------------------
// Class registration
// -------------------------------------------------------------------------

bool SSButton::RegisterWindowClass( HINSTANCE hInstance )
{
  if( s_classRegistered ) return true;

  WNDCLASSEX wc = {};
  wc.cbSize = sizeof( WNDCLASSEX );
  wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
  wc.lpfnWndProc = SSButton::WindowProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursor( nullptr, IDC_ARROW );
  wc.hbrBackground = nullptr; // handled in WM_ERASEBKGND / WM_PAINT
  wc.lpszClassName = SSBUTTON_CLASS;

  if( RegisterClassEx( &wc ) )
  {
    s_classRegistered = true;
    return true;
  }
  // Already registered by a previous instance is not an error
  return ( GetLastError() == ERROR_CLASS_ALREADY_EXISTS );
}

// -------------------------------------------------------------------------
// Creation
// -------------------------------------------------------------------------

// Keeps a label inside SSBUTTON_MAX_TEXT_LENGTH. Every path that hands text to
// USER32 goes through here, so no caller can trip the 65,535-character window
// text limit — a phrase or category name long enough to do that would leave the
// button uncreated (CreateWindowEx returns NULL) or blank (SetWindowText
// reports success and stores nothing), with no error anywhere.
static std::wstring ClampButtonText( const std::wstring & text )
{
  if( text.length() <= SSBUTTON_MAX_TEXT_LENGTH ) return text;
  return text.substr( 0, SSBUTTON_MAX_TEXT_LENGTH - 1 ) + L"\x2026"; // horizontal ellipsis
}

HWND SSButton::Create( HWND hwndParent, HINSTANCE hInstance, int id,
  const std::wstring & text,
  int x, int y, int w, int h,
  DWORD style, DWORD exStyle,
  const SSButtonConfig & config )
{
  RegisterWindowClass( hInstance );

  SetConfig( config );
  m_style = style;
  m_exStyle = exStyle;
  const std::wstring clamped = ClampButtonText( text );
  m_text = clamped;

  m_hwnd = CreateWindowEx(
    exStyle,
    SSBUTTON_CLASS,
    clamped.c_str(),
    style | WS_CHILD,
    x, y, w, h,
    hwndParent,
    (HMENU) (UINT_PTR) id,
    hInstance,
    this
  );

  return m_hwnd;
}

// -------------------------------------------------------------------------
// Public setters
// -------------------------------------------------------------------------

void SSButton::SetConfig( const SSButtonConfig & config )
{
  if( config.iconFileFullPath != m_config.iconFileFullPath )
  {
    ReleaseIcon();
    if( config.iconType == SSButtonIconType::StandardIcon && !config.iconFileFullPath.empty() )
    {
      LoadIconFile( config.iconFileFullPath, config.iconSize );
    }
  }
  // Switching icon TYPE away from StandardIcon: drop the loaded handle even if path is unchanged.
  else if( config.iconType != SSButtonIconType::StandardIcon )
  {
    ReleaseIcon();
  }

  m_config = config;

  if( m_config.bgType == SSButtonBackground::Color )
  {
    SetColors( m_config.bgColor );
  }
  else
  {
    SetSystemColors( m_config.textColorType == SSButtonTextColor::Default );
  }

  m_config.borderWidth = min( 2, max( 0, m_config.borderWidth ) ); // sanitize border width to avoid drawing glitches

  if( m_hwnd ) InvalidateRect( m_hwnd, nullptr, TRUE );
}

void SSButton::SetColors( COLORREF backgroundColor, COLORREF textColor, COLORREF hoverColor, COLORREF pressedColor, COLORREF disabledColor )
{
  if( backgroundColor != CLR_NONE )
  {
    m_config.bgType = SSButtonBackground::Color;
    m_config.bgColor = backgroundColor;
    m_backgroundColor = backgroundColor;
  }

  if( textColor != CLR_NONE )
  {
    m_config.textColorType = SSButtonTextColor::Custom;
    m_config.textColor = textColor;
    m_textColor = textColor;
  }

  if( m_config.bgType == SSButtonBackground::Color )
  {
    m_hoverColor = ( hoverColor == CLR_NONE ) ? AdjustBrightnessDelta( m_backgroundColor, 18 ) : hoverColor;
    m_pressedColor = ( pressedColor == CLR_NONE ) ? AdjustBrightnessDelta( m_backgroundColor, -25 ) : pressedColor;
    m_disabledColor = ( disabledColor == CLR_NONE ) ? AdjustBrightnessDelta( m_backgroundColor, 20 ) : disabledColor;

    m_highlightBorderColor = AdjustBrightnessFactor( m_backgroundColor, 1.45f );
    m_lightBorderColor = AdjustBrightnessFactor( m_backgroundColor, 1.15f );
    m_shadowBorderColor = AdjustBrightnessFactor( m_backgroundColor, 0.75f );
    m_darkShadowBorderColor = AdjustBrightnessFactor( m_backgroundColor, 0.55f );
  }

  Invalidate();
}


void SSButton::SetSystemColors( bool includeTextColor )
{
  m_config.bgType = SSButtonBackground::Default;
  if( includeTextColor )
    m_config.textColorType = SSButtonTextColor::Default;

  // Always cache an actual text color: the rounded-border focus rect reads
  // m_textColor for its pen, and CreatePen(CLR_NONE) yields a garbage color.
  m_textColor = ( m_config.textColorType == SSButtonTextColor::Custom )
    ? m_config.textColor
    : GetSysColor( COLOR_BTNTEXT );
  m_backgroundColor = GetSysColor( COLOR_BTNFACE );
  m_hoverColor = AdjustBrightnessDelta( m_backgroundColor, 18 );
  m_pressedColor = AdjustBrightnessDelta( m_backgroundColor, -25 );
  m_disabledColor = AdjustBrightnessDelta( m_backgroundColor, 20 );
  m_highlightBorderColor = GetSysColor( COLOR_BTNHIGHLIGHT );
  m_lightBorderColor = GetSysColor( COLOR_3DLIGHT );
  m_shadowBorderColor = GetSysColor( COLOR_BTNSHADOW );
  m_darkShadowBorderColor = GetSysColor( COLOR_3DDKSHADOW );

  Invalidate();
}

void SSButton::SetIcon( const std::wstring & iconFileFullPath, int iconSize, bool updateIconPosition, SSButtonIconPosition iconPosition )
{
  if( iconFileFullPath.empty() ) { NoIcon(); return; }

  if( m_config.iconType == SSButtonIconType::StandardIcon &&
    m_config.iconFileFullPath == iconFileFullPath &&
    m_config.iconSize == iconSize )
  {
    if( updateIconPosition )
      m_config.iconPosition = iconPosition;
    return; // no change
  }

  m_config.iconType = SSButtonIconType::StandardIcon;
  m_config.iconFileFullPath = iconFileFullPath;
  m_config.iconSize = iconSize;
  if( updateIconPosition )
    m_config.iconPosition = iconPosition;
  ReleaseIcon();
  LoadIconFile( iconFileFullPath, iconSize );
  Invalidate();
}

void SSButton::SetEmoji( const std::wstring & emoji, int iconSize, bool updateIconPosition, SSButtonIconPosition iconPosition )
{
  if( emoji.empty() ) { NoIcon(); return; }

  m_config.iconType = SSButtonIconType::Emoji;
  m_config.emoji = emoji;
  if( updateIconPosition )
    m_config.iconPosition = iconPosition;
  m_config.iconSize = iconSize;
  ReleaseIcon(); // drop any previously loaded standard icon
  m_config.iconFileFullPath.clear();
  Invalidate();
}

void SSButton::NoIcon()
{
  m_config.iconType = SSButtonIconType::None;
  m_config.iconFileFullPath.clear();
  m_config.emoji.clear();
  ReleaseIcon();
  Invalidate();
}

void SSButton::SetCornerRadius( int radius )
{
  if( radius > 0 )
  {
    m_config.borderStyle = SSButtonBorderStyle::Rounded;
    m_config.cornerRadius = radius;
  }
  else
  {
    m_config.cornerRadius = 6;
    m_config.borderStyle = SSButtonBorderStyle::Square;
  }
  Invalidate();
}

void SSButton::SetBorderWidth( int width )
{
  m_config.borderWidth = max( 0, min( 2, width ) );
  Invalidate();
}

void SSButton::SetFont( HFONT hFont, bool redraw )
{
  m_hExternalFont = hFont;
  if( m_hwnd )
    SendMessage( m_hwnd, WM_SETFONT, (WPARAM) hFont, redraw ? TRUE : FALSE );
}

void SSButton::SetText( const std::wstring & text )
{
  // SetWindowText triggers WM_SETTEXT which already updates m_text.
  const std::wstring clamped = ClampButtonText( text );
  if( m_hwnd ) SetWindowText( m_hwnd, clamped.c_str() );
  else        m_text = clamped; // no HWND yet — still keep the cached text in sync
}

void SSButton::SetDisplayText( const std::wstring & text, HFONT hFont )
{
  m_displayText = ClampButtonText( text );
  m_hDisplayFont = hFont;
  Invalidate();
}

void SSButton::SetStyle( DWORD style, bool reframe )
{
  if( !m_hwnd ) return;
  SetWindowLongPtr( m_hwnd, GWL_STYLE, (LONG_PTR) style );
  m_style = style;
  if( reframe )
    SetWindowPos( m_hwnd, nullptr, 0, 0, 0, 0,
      SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED );
  InvalidateRect( m_hwnd, nullptr, TRUE );
}

void SSButton::updateRtlExStyle( bool isRtl )
{
  if( !m_hwnd ) return;
  DWORD exStyle = (DWORD) GetWindowLongPtr( m_hwnd, GWL_EXSTYLE );
  if( isRtl )
    exStyle |= ( WS_EX_LAYOUTRTL | WS_EX_RTLREADING );
  else
    exStyle &= ~( WS_EX_LAYOUTRTL | WS_EX_RTLREADING );
  SetWindowLongPtr( m_hwnd, GWL_EXSTYLE, (LONG_PTR) exStyle );
  m_exStyle = exStyle;
  SetWindowPos( m_hwnd, nullptr, 0, 0, 0, 0,
    SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED );
  InvalidateRect( m_hwnd, nullptr, TRUE );
}

void SSButton::SetPos( int x, int y, int w, int h, UINT swpFlags )
{
  if( m_hwnd ) SetWindowPos( m_hwnd, nullptr, x, y, w, h, swpFlags );
}

void SSButton::Invalidate( bool eraseBackground )
{
  if( m_hwnd ) InvalidateRect( m_hwnd, nullptr, eraseBackground ? TRUE : FALSE );
}

bool SSButton::GetWindowRect( RECT & rc ) const
{
  if( !m_hwnd ) return false;
  return ::GetWindowRect( m_hwnd, &rc ) != FALSE;
}

void SSButton::SetFocus()
{
  if( m_hwnd ) ::SetFocus( m_hwnd );
}

void SSButton::SetEnabled( bool enabled )
{
  if( m_hwnd ) EnableWindow( m_hwnd, enabled ? TRUE : FALSE );
}

void SSButton::SetDwellEnabled( bool enabled )
{
  // Armed after being off (a dialog's delayed arming): until the cursor really
  // moves, a mouse move at the same spot - Windows sends one when windows
  // change under a still cursor - must not start a dwell (BTN-F75).
  if( enabled && !m_dwellEnabled )
    m_dwellAwaitMove = GetCursorPos( &m_dwellArmPoint ) != FALSE;
  m_dwellEnabled = enabled;
  if( !enabled ) CancelDwell(); // abort any fixation already underway
}

bool SSButton::IsEnabled() const
{
  return m_hwnd && IsWindowEnabled( m_hwnd ) != FALSE;
}

void SSButton::Show( bool show )
{
  if( m_hwnd ) ShowWindow( m_hwnd, show ? SW_SHOWNA : SW_HIDE );
}

void SSButton::Destroy()
{
  if( m_hwnd && IsWindow( m_hwnd ) )
    DestroyWindow( m_hwnd ); // WM_DESTROY clears m_hwnd
}

// -------------------------------------------------------------------------
// Private helpers
// -------------------------------------------------------------------------

COLORREF SSButton::ResolvedTextColor( bool isEnabled ) const
{
  if( !isEnabled ) return GetSysColor( COLOR_GRAYTEXT );
  if( m_config.textColorType == SSButtonTextColor::Custom ) return m_config.textColor;
  return GetSysColor( COLOR_BTNTEXT );
}

COLORREF SSButton::ResolvedBgColor( bool isEnabled ) const
{
  if( !isEnabled )  return m_disabledColor;
  if( m_pressed )   return m_pressedColor;
  if( m_hovered || m_gazeHovered ) return m_hoverColor; // BTN-F66: gaze hover looks like mouse hover
  if( m_focused )   return m_hoverColor;
  return m_backgroundColor;
}

// -------------------------------------------------------------------------
// BTN-F75: dialog push buttons -> SSButtons
// -------------------------------------------------------------------------
namespace
{
  constexpr UINT_PTR DIALOG_BUTTONS_SUBCLASS_ID = 0x5B75;
  constexpr UINT_PTR DIALOG_BUTTONS_ARM_TIMER_ID = 0x5B75; // unlikely to clash with a host's timers

  struct DialogButtons
  {
    std::vector<std::unique_ptr<SSButton>> buttons; // unique_ptr: SSButton must not move once created
  };

  // Owns the converted buttons for the dialog's lifetime and arms their dwell.
  LRESULT CALLBACK DialogButtonsSubclassProc( HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam,
    UINT_PTR subclassId, DWORD_PTR refData )
  {
    DialogButtons * owned = reinterpret_cast<DialogButtons *>( refData );
    switch( msg )
    {
      case WM_TIMER:
        if( wParam == DIALOG_BUTTONS_ARM_TIMER_ID )
        {
          KillTimer( hDlg, DIALOG_BUTTONS_ARM_TIMER_ID );
          for( auto & b : owned->buttons )
            b->SetDwellEnabled( true );
          return 0;
        }
        break;

      case WM_NCDESTROY:
        // The child HWNDs are already gone; SSButton's destructor copes.
        KillTimer( hDlg, DIALOG_BUTTONS_ARM_TIMER_ID );
        RemoveWindowSubclass( hDlg, DialogButtonsSubclassProc, subclassId );
        delete owned;
        break;
    }
    return DefSubclassProc( hDlg, msg, wParam, lParam );
  }

  // A standard button's "&" marks its underlined shortcut letter and "&&" is a
  // literal "&"; SSButton draws text as written (DT_NOPREFIX, so a "&" key
  // shows), so the copy drops the markers: Windows' own dialogs use them.
  void RemoveShortcutMarkers( wchar_t * text )
  {
    wchar_t * out = text;
    for( const wchar_t * in = text; *in; ++in )
    {
      if( *in == L'&' )
      {
        if( in[1] != L'&' )
          continue;  // a marker: drop it
        ++in;        // "&&": keep one
      }
      *out++ = *in;
    }
    *out = L'\0';
  }
}

void SSButton::ConvertDialogPushButtons( HWND hDlg )
{
  if( !hDlg ) return;

  std::vector<HWND> pushButtons;
  for( HWND h = GetWindow( hDlg, GW_CHILD ); h; h = GetWindow( h, GW_HWNDNEXT ) )
  {
    wchar_t cls[16] = {};
    if( !GetClassNameW( h, cls, ARRAYSIZE( cls ) ) || _wcsicmp( cls, L"Button" ) != 0 )
      continue;
    const LONG_PTR type = GetWindowLongPtr( h, GWL_STYLE ) & BS_TYPEMASK;
    if( type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON )
      pushButtons.push_back( h );
  }
  if( pushButtons.empty() ) return;

  // The owner first: without it nothing is converted (the standard buttons stay).
  auto * owned = new DialogButtons();
  if( !SetWindowSubclass( hDlg, DialogButtonsSubclassProc, DIALOG_BUTTONS_SUBCLASS_ID, (DWORD_PTR) owned ) )
  {
    delete owned;
    return;
  }
  HINSTANCE hInst = (HINSTANCE) GetWindowLongPtr( hDlg, GWLP_HINSTANCE );

  SSButtonConfig cfg; // default square border, like the message dialog's buttons

  for( HWND old : pushButtons )
  {
    const int id = GetDlgCtrlID( old );
    const LONG_PTR style = GetWindowLongPtr( old, GWL_STYLE );
    const LONG_PTR exStyle = GetWindowLongPtr( old, GWL_EXSTYLE );

    // Whole-rect mapping so a mirrored dialog gives the right left edge.
    RECT rc;
    ::GetWindowRect( old, &rc );
    MapWindowPoints( HWND_DESKTOP, hDlg, reinterpret_cast<POINT *>( &rc ), 2 );
    const int x = min( rc.left, rc.right ), w = abs( rc.right - rc.left );

    wchar_t text[SSBUTTON_MAX_TEXT_LENGTH] = {};
    GetWindowTextW( old, text, ARRAYSIZE( text ) );
    RemoveShortcutMarkers( text ); // the label as the standard button showed it
    HFONT font = (HFONT) SendMessage( old, WM_GETFONT, 0, 0 );

    DWORD newStyle = WS_CHILD | BS_CENTER | BS_VCENTER;
    newStyle |= (DWORD) ( style & ( WS_VISIBLE | WS_TABSTOP | WS_GROUP | WS_DISABLED ) );

    auto button = std::make_unique<SSButton>();
    HWND created = button->Create( hDlg, hInst, id, text, x, rc.top, w, rc.bottom - rc.top,
      newStyle, (DWORD) ( exStyle & ( WS_EX_LAYOUTRTL | WS_EX_RTLREADING ) ), cfg );
    if( !created ) continue; // keep the standard button rather than lose it
    if( font ) button->SetFont( font, false );
    button->SetDwellEnabled( false ); // armed by DIALOG_BUTTONS_ARM_TIMER_ID

    // Same Tab position: insert right after the original, then remove it.
    SetWindowPos( created, old, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE );
    const bool wasDefault = ( style & BS_TYPEMASK ) == BS_DEFPUSHBUTTON;
    DestroyWindow( old );
    if( wasDefault ) // Enter in an edit box still means this button
      SendMessage( hDlg, DM_SETDEFID, id, 0 );

    owned->buttons.push_back( std::move( button ) );
  }

  if( !owned->buttons.empty() )
    SetTimer( hDlg, DIALOG_BUTTONS_ARM_TIMER_ID, SSBUTTON_DIALOG_DWELL_ARM_MS, nullptr );
  // (An empty owner is still freed by the subclass on WM_NCDESTROY.)
}

bool SSButton::HandleMessage( HWND, UINT, WPARAM, LPARAM, LRESULT & )
{
  return false; // BTN-F83: a plain button handles everything in WindowProc
}

// Send BN_CLICKED to the parent, mirroring standard BUTTON behaviour
void SSButton::FireClick( HWND hwnd )
{
  OnBeforeClick(); // BTN-F83: e.g. a checkbox flips its state first
  HWND parent = GetParent( hwnd );
  if( parent )
    SendMessage( parent, WM_COMMAND,
      MAKEWPARAM( GetDlgCtrlID( hwnd ), BN_CLICKED ),
      (LPARAM) hwnd );
}

// -------------------------------------------------------------------------
// Dwell-click (gaze activation)
// -------------------------------------------------------------------------

// Bottom-edge progress strip, inset to sit inside the button border. The
// progress of a second stage runs along the top edge instead, so the user can
// tell it from the first (REQ-F107).
RECT SSButton::DwellProgressRect( const RECT & client ) const
{
  RECT bar;
  bar.left = client.left + m_config.borderWidth;
  bar.right = client.right - m_config.borderWidth;
  if( m_dwellHeld && m_dwellRepeat == SSButtonDwellRepeat::SecondStage )
  {
    bar.top = client.top + m_config.borderWidth;
    bar.bottom = bar.top + SSBUTTON_DWELL_BAR_HEIGHT;
    return bar;
  }
  bar.bottom = client.bottom - m_config.borderWidth;
  bar.top = bar.bottom - SSBUTTON_DWELL_BAR_HEIGHT;
  return bar;
}

// BTN-F67: a left-button press held on a button set to repeat or to a second
// stage does with the mouse what holding the gaze does (REQ-F106/F107): after
// the policy's time it fires, then repeats, or sends the second stage once.
// The pointer must be on the button; off it, the clock starts again. A finger
// or pen (BTN-F96) does not move the cursor: its own position counts then.
void SSButton::UpdateMouseHold()
{
  if( !m_pressed || !IsEnabled() || m_dwellRepeat == SSButtonDwellRepeat::Once || m_dwellRepeatMs == 0 )
  {
    EndMouseHold();
    return;
  }
  POINT pt = m_pointerPt;
  RECT rc;
  if( !m_pointerDown )
    GetCursorPos( &pt );
  ScreenToClient( m_hwnd, &pt );
  GetClientRect( m_hwnd, &rc );
  if( !PtInRect( &rc, pt ) )
  {
    m_mouseHoldStartTick = GetTickCount();
    return;
  }
  const DWORD late = GetTickCount() - m_mouseHoldStartTick;
  if( late < m_dwellRepeatMs )
    return;
  // The next interval counts from when this one was due, so the timer's tick
  // does not slow the repeats; a whole interval behind starts again from now.
  m_mouseHoldStartTick = late - m_dwellRepeatMs < m_dwellRepeatMs ? m_mouseHoldStartTick + m_dwellRepeatMs : GetTickCount();
  m_mouseHoldFired = true;
  m_lastActivation = SSButtonActivation::Mouse;
  HWND hwnd = m_hwnd;
  if( m_dwellRepeat == SSButtonDwellRepeat::RepeatWhileHeld )
  {
    FireClick( hwnd ); // the handler may destroy the button: nothing after this
    return;
  }
  // Second stage: the click, then the notification, once.
  EndMouseHold();
  FireClick( hwnd );
  if( !IsWindow( hwnd ) )
    return; // the handler destroyed the button
  HWND parent = GetParent( hwnd );
  if( parent )
    SendMessage( parent, WM_COMMAND, MAKEWPARAM( GetDlgCtrlID( hwnd ), SSBN_DWELLSECONDSTAGE ), (LPARAM) hwnd );
}

void SSButton::EndMouseHold()
{
  if( m_mouseHold && m_hwnd )
    KillTimer( m_hwnd, SSBUTTON_HOLD_TIMER_ID );
  m_mouseHold = false;
}

// BTN-F61 / BTN-F96: the left mouse button, a finger or a pen goes down on the
// button. The mouse also captures itself; a finger or pen is held by Windows.
void SSButton::BeginPress()
{
  // A real press cancels any in-progress dwell and starts a cooldown so gaze
  // and physical input can't double-activate the same button.
  CancelDwell();
  m_dwellCooldownUntil = GetTickCount() + SSDwellConfig::Instance().GetCooldownMs();
  m_pressed = true;
  // BTN-F67: a button set to repeat or to a second stage watches the hold.
  m_mouseHoldFired = false;
  if( m_dwellRepeat != SSButtonDwellRepeat::Once && m_dwellRepeatMs > 0 )
  {
    m_mouseHold = true;
    m_mouseHoldStartTick = GetTickCount();
    SetTimer( m_hwnd, SSBUTTON_HOLD_TIMER_ID, SSBUTTON_DWELL_INTERVAL, nullptr );
  }
  if( !m_noActivate ) // BTN-F95: SetFocus would activate our window
    ::SetFocus( m_hwnd );
  InvalidateRect( m_hwnd, nullptr, FALSE );
}

// BTN-F61 / BTN-F96: it comes up; a click when on the button, unless the hold
// fired already (BTN-F67).
void SSButton::EndPress( bool inside )
{
  const bool held = m_mouseHoldFired;
  HWND hwnd = m_hwnd;
  EndMouseHold();
  m_mouseHoldFired = false;
  if( GetCapture() == hwnd )
    ReleaseCapture();
  m_pressed = false;
  InvalidateRect( hwnd, nullptr, FALSE );
  if( !held && inside && IsWindowEnabled( hwnd ) )
  {
    m_lastActivation = SSButtonActivation::Mouse;
    FireClick( hwnd );
  }
}

void SSButton::SetDwellRepeat( SSButtonDwellRepeat policy, UINT timeMs )
{
  CancelDwell(); // a change never takes effect in the middle of a dwell
  m_dwellRepeat = timeMs > 0 ? policy : SSButtonDwellRepeat::Once;
  m_dwellRepeatMs = timeMs;
}

// REQ-F106 / REQ-F107: the repeats, or the second stage, are over. From here
// the button is where a button that fires once is right after firing: in its
// cooldown, and blocked until the pointer moves away (REQ-F95).
void SSButton::EndHeldDwell()
{
  if( !m_dwellHeld ) return;
  m_dwellHeld = false;
  m_dwellCooldownUntil = GetTickCount() + SSDwellConfig::Instance().GetCooldownMs();
  if( SSDwellConfig::Instance().GetRearmOnLeave() && m_hwnd )
  {
    s_rearmForced = false;
    s_rearmAnchor = m_dwellHeldPoint;
    ClientToScreen( m_hwnd, &s_rearmAnchor );
    s_rearmLastPointTick = GetTickCount();
    s_rearmPending = true;
  }
}

void SSButton::StartDwell()
{
  m_dwellStartTick = GetTickCount();
  m_dwellLastPointTick = m_dwellStartTick;
  m_dwellLastAnyPointTick = m_dwellStartTick;
  m_dwellFireGeneration = s_fireGeneration; // REQ-F111
  m_dwellPaused = false;
  m_dwellProgress = 0.0f;
  // SetTimer returns the id we passed in; a non-zero value flags "dwelling".
  m_dwellTimerId = SetTimer( m_hwnd, SSBUTTON_DWELL_TIMER_ID, SSBUTTON_DWELL_INTERVAL, nullptr );
}

// REQ-F12 / REQ-F15 (2026-11-25): while the point is off the button (beyond
// its margin) or missing, the dwell pauses: the bar stays and the clock stops.
// On return the start moves forward by the time away, so the bar goes on from
// where it stopped and a dwell never fires the moment the point comes back.
void SSButton::PauseDwell()
{
  if( m_dwellPaused ) return;
  m_dwellPaused = true;
  m_dwellPausedSinceTick = GetTickCount();
}

void SSButton::ResumeDwell()
{
  if( !m_dwellPaused ) return;
  m_dwellPaused = false;
  const DWORD away = GetTickCount() - m_dwellPausedSinceTick;
  m_dwellStartTick += away;
  if( m_dwellHeld ) m_dwellHeldStartTick += away;
}

void SSButton::CancelDwell()
{
  if( !m_dwellTimerId ) return;
  KillTimer( m_hwnd, SSBUTTON_DWELL_TIMER_ID );
  m_dwellTimerId = 0;
  EndHeldDwell(); // the point left, or dwell stopped, while repeating or in a second stage
  if( m_dwellProgress != 0.0f )
  {
    m_dwellProgress = 0.0f;
    if( m_hwnd ) InvalidateRect( m_hwnd, nullptr, FALSE ); // erase the progress bar
  }
}

// Static: arm gaze dwell on whatever SSButton is under the given screen point.
// The app's gaze poller calls this in HID modes (the OS cursor doesn't move, so
// WM_MOUSEMOVE never arms the button). Once armed, the button's own timer
// (UpdateDwell) re-samples the tracking point, advances, fires, and cancels when
// gaze leaves — so we only need to start it here, and only if not already running.
bool SSButton::RouteGaze( POINT screenPt )
{
  HWND h = WindowFromPoint( screenPt );
  SSButton * b = FromHwnd( h ); // nullptr for another process's SSButton (BTN-N06)
  if( !b ) return false;
  POINT cp = screenPt;
  ScreenToClient( h, &cp );
  if( !b->DwellActive() )
    b->OnDwellMouseMove( cp );
  return true;
}

void SSButton::NoteTrackingPoint( bool hasPoint, POINT screenPt )
{
  if( !s_rearmPending ) return;
  if( hasPoint )
    RearmBlocks( screenPt );
  else if( GetTickCount() - s_rearmLastPointTick > SSBUTTON_DWELL_GAP_MS )
    s_rearmPending = false; // gaze gone past a blink: looking away re-arms
}

// --- Gaze hover (dwell spec REQ-F103, BTN-F66) -------------------------------
// The highlighted button is tracked by HWND, never by pointer: a button that
// is destroyed (or moved to another SSButton object) is looked up afresh.
namespace
{
  HWND  s_gazeHoverHwnd = nullptr;
  DWORD s_gazeHoverLastPointTick = 0;
}

// The window must belong to this process (BTN-N06): another application built
// from the same code registers the same class name, and its GWLP_USERDATA holds
// a pointer that is only valid in that process. A point on the screen (gaze)
// can land on such a window, so the class name alone proves nothing.
SSButton * SSButton::FromHwnd( HWND h )
{
  if( !h || !IsWindow( h ) ) return nullptr;
  DWORD pid = 0;
  if( !GetWindowThreadProcessId( h, &pid ) || pid != GetCurrentProcessId() )
    return nullptr;
  wchar_t cls[16] = {};
  if( !GetClassName( h, cls, ARRAYSIZE( cls ) ) || wcscmp( cls, SSBUTTON_CLASS ) != 0 )
    return nullptr;
  return reinterpret_cast<SSButton *>( GetWindowLongPtr( h, GWLP_USERDATA ) );
}

void SSButton::SetGazeHovered( HWND h, bool on )
{
  SSButton * b = FromHwnd( h );
  if( !b || b->m_gazeHovered == on ) return;
  b->m_gazeHovered = on;
  InvalidateRect( h, nullptr, FALSE );
}

void SSButton::UpdateGazeHover( bool hasPoint, POINT screenPt )
{
  HWND target = s_gazeHoverHwnd;
  if( hasPoint )
  {
    s_gazeHoverLastPointTick = GetTickCount();
    HWND h = WindowFromPoint( screenPt ); // skips hidden and disabled windows
    target = FromHwnd( h ) ? h : nullptr;
  }
  else if( GetTickCount() - s_gazeHoverLastPointTick > SSBUTTON_DWELL_GAP_MS )
  {
    target = nullptr; // gaze gone past a blink
  }
  if( target == s_gazeHoverHwnd ) return; // nothing changed: no repaint
  SetGazeHovered( s_gazeHoverHwnd, false );
  SetGazeHovered( target, true );
  s_gazeHoverHwnd = target;
}

void SSButton::ClearGazeHover()
{
  if( !s_gazeHoverHwnd ) return;
  SetGazeHovered( s_gazeHoverHwnd, false );
  s_gazeHoverHwnd = nullptr;
}

// Current tracking point (cursor today, HID gaze later) in this button's
// client coordinates, chosen by the active dwell mode. The provider chain
// reports virtual-desktop pixels, which we map into client space — correct on
// secondary monitors and under per-monitor DPI.
bool SSButton::GetTrackingPoint( POINT & clientPt ) const
{
  if( !m_hwnd ) return false;

  GazeProviderChain & chain = GazeProviderChain::Instance();
  GazeSample s;
  bool got = false;
  const SSDwellConfig & cfg = SSDwellConfig::Instance();
  switch( cfg.GetActiveMode() )
  {
    case SSDwellMode::MouseDwell: got = chain.GetCursorSample( &s ); break;
    case SSDwellMode::HidDwell:   got = chain.GetHidDwellSample( &s ); break;
    default:                      return false; // Off / ExternalClick: no dwell
  }
  if( !got || !s.valid ) return false;

  clientPt = s.screenPoint;
  ScreenToClient( m_hwnd, &clientPt );
  return true;
}

// REQ-F15 (2026-11-25): a point off the button but within the margin of its
// edge counts as on it while dwelling, unless it lands on another
// dwell-enabled SSButton (so looking at a neighbour never keeps this dwell).
// The margin has its own value since 2026-11-27; it was the tolerance radius,
// which the move-away of REQ-F95 needs larger than a margin can be.
bool SSButton::InDwellMargin( POINT clientPt, const RECT & rc ) const
{
  const long margin = (long) SSDwellConfig::Instance().GetMarginPx();
  if( margin <= 0 ) return false;
  const long dx = clientPt.x < rc.left ? rc.left - clientPt.x : ( clientPt.x >= rc.right ? clientPt.x - rc.right + 1 : 0 );
  const long dy = clientPt.y < rc.top ? rc.top - clientPt.y : ( clientPt.y >= rc.bottom ? clientPt.y - rc.bottom + 1 : 0 );
  if( dx * dx + dy * dy > margin * margin ) return false;
  POINT screenPt = clientPt;
  ClientToScreen( m_hwnd, &screenPt );
  SSButton * other = FromHwnd( WindowFromPoint( screenPt ) );
  if( other && other != this && other->m_dwellEnabled && other->IsEnabled() ) return false;
  return true;
}

// Called on every WM_MOUSEMOVE. In cursor modes this arms the fixation when the
// cursor first lands; a dwell under way is UpdateDwell's (REQ-F12). In HID
// modes the gaze router calls this with the gaze point; WM_MOUSEMOVE never
// reaches it in HidDwell.
void SSButton::OnDwellMouseMove( POINT pt )
{
  SSDwellConfig & cfg = SSDwellConfig::Instance();
  if( !cfg.IsDwellActive() || !m_dwellEnabled || !IsEnabled() )
  {
    CancelDwell();
    return;
  }

  DWORD now = GetTickCount();
  if( now < m_dwellCooldownUntil ) return; // post-activation dead time

  if( !DwellActive() )
  {
    POINT screenPt = pt;
    ClientToScreen( m_hwnd, &screenPt );
    if( RearmBlocks( screenPt ) ) return; // REQ-F95: still where the last dwell fired
    StartDwell();
    return;
  }

  // REQ-F12 (since 2026-11-24, SPK-12): a dwell under way goes on wherever
  // the point is on the button; the timer (UpdateDwell) does the rest.
}

// WM_TIMER tick: re-sample the tracking point from the provider chain, keep the
// fixation alive while it stays on the button (or its margin, or off it for no
// longer than LeaveGrace: REQ-F15), and once the
// fixation time is reached, stop, enter cooldown, and fire the click exactly
// like a real one. Reading the chain here (not cached WM_MOUSEMOVE coords) is
// what lets a future HID provider drive dwell with the cursor frozen.
void SSButton::UpdateDwell()
{
  SSDwellConfig & cfg = SSDwellConfig::Instance();
  if( !cfg.IsDwellActive() || !m_dwellEnabled || !IsEnabled() )
  {
    CancelDwell();
    return;
  }

  // REQ-F111: another button fired since this dwell started.
  if( m_dwellFireGeneration != s_fireGeneration )
  {
    CancelDwell();
    return;
  }

  POINT pt;
  if( !GetTrackingPoint( pt ) )
  {
    // No point (HidDwell without cursor fallback: a blink, or the user looked
    // away). Never fire blind: pause through a short gap (REQ-F12), cancel
    // after it.
    PauseDwell();
    if( GetTickCount() - m_dwellLastAnyPointTick > SSBUTTON_DWELL_GAP_MS )
      CancelDwell();
    return;
  }
  m_dwellLastAnyPointTick = GetTickCount();

  RECT rc;
  GetClientRect( m_hwnd, &rc );
  if( !PtInRect( &rc, pt ) )
  {
    // A held button (REQ-F106/F107) ends its hold as soon as the point
    // leaves the button itself, as before.
    if( m_dwellHeld )
    {
      CancelDwell();
      return;
    }
    // REQ-F15 (since 2026-11-25): within the margin of the edge (MarginPx),
    // and not on another dwell-enabled button, the point counts as on the
    // button: the dwell advances and may fire. Beyond it the dwell pauses,
    // bar and clock, and is cancelled after LeaveGrace.
    if( !InDwellMargin( pt, rc ) )
    {
      PauseDwell();
      if( GetTickCount() - m_dwellLastPointTick > cfg.GetLeaveGraceMs() )
        CancelDwell();
      return;
    }
  }
  m_dwellLastPointTick = GetTickCount(); // the last point on the button or its margin
  ResumeDwell(); // REQ-F15: the time away does not count

  if( m_dwellHeld )
  {
    // REQ-F106 / REQ-F107: the button fired by dwell and the point is still
    // on it. No tolerance and no lock-on here: staying on the button is all
    // that counts.
    m_dwellHeldPoint = pt;
    const DWORD held = GetTickCount() - m_dwellHeldStartTick;
    if( held < m_dwellRepeatMs )
    {
      m_dwellProgress = (float) held / (float) m_dwellRepeatMs;
      InvalidateRect( m_hwnd, nullptr, FALSE );
      return;
    }
    m_dwellProgress = 0.0f;
    InvalidateRect( m_hwnd, nullptr, FALSE );
    if( m_dwellRepeat == SSButtonDwellRepeat::RepeatWhileHeld )
    {
      // The next interval counts from when this one was due, so the timer's
      // tick does not slow the repeats; a whole interval behind starts again
      // from now, with no burst to catch up.
      m_dwellHeldStartTick = held - m_dwellRepeatMs < m_dwellRepeatMs ? m_dwellHeldStartTick + m_dwellRepeatMs : GetTickCount();
      m_lastActivation = SSButtonActivation::Dwell;
      m_dwellFireGeneration = ++s_fireGeneration; // REQ-F111: other dwells end
      FireClick( m_hwnd ); // the handler may destroy the button: nothing after this
      return;
    }
    // Second stage complete: over, then tell the parent.
    KillTimer( m_hwnd, SSBUTTON_DWELL_TIMER_ID );
    m_dwellTimerId = 0;
    EndHeldDwell();
    HWND hwnd = m_hwnd;
    HWND parent = GetParent( hwnd );
    if( parent )
      SendMessage( parent, WM_COMMAND, MAKEWPARAM( GetDlgCtrlID( hwnd ), SSBN_DWELLSECONDSTAGE ), (LPARAM) hwnd );
    return;
  }

  // REQ-F12 (since 2026-11-24, SPK-12): no tolerance while dwelling: drift
  // and jitter on the button never restart the dwell. ToleranceRadius is
  // only the move-away distance of REQ-F95; the margin of REQ-F15 is
  // MarginPx (since 2026-11-27).

  // REQ-F104: the first lockOn ms of a fixation only "lock on" — no progress
  // bar yet — so a glance across buttons shows nothing. 0 behaves exactly as
  // before.
  const DWORD lockOn = cfg.GetLockOnMs();
  DWORD sinceStart = GetTickCount() - m_dwellStartTick;
  if( sinceStart < lockOn )
  {
    if( m_dwellProgress != 0.0f )
    {
      m_dwellProgress = 0.0f;
      InvalidateRect( m_hwnd, nullptr, FALSE );
    }
    return;
  }

  // REQ-F108: the button's own dwell time, when it has one.
  UINT total = m_dwellOwnTimeMs > 0 ? m_dwellOwnTimeMs : cfg.GetDwellTimeMs();
  if( total == 0 ) total = 1;
  DWORD elapsed = sinceStart - lockOn;

  if( elapsed >= total && m_dwellRepeat != SSButtonDwellRepeat::Once && m_dwellRepeatMs > 0 )
  {
    // REQ-F106 / REQ-F107: fire, and keep watching the point: the timer goes
    // on, with no cooldown and no re-arm block until the hold ends.
    m_dwellHeld = true;
    m_dwellHeldStartTick = GetTickCount();
    m_dwellHeldPoint = pt;
    m_dwellProgress = 0.0f;
    m_lastActivation = SSButtonActivation::Dwell;
    m_dwellFireGeneration = ++s_fireGeneration; // REQ-F111: other dwells end
    InvalidateRect( m_hwnd, nullptr, FALSE );
    FireClick( m_hwnd ); // the handler may destroy the button: nothing after this
    return;
  }

  if( elapsed >= total )
  {
    KillTimer( m_hwnd, SSBUTTON_DWELL_TIMER_ID );
    m_dwellTimerId = 0;
    m_dwellProgress = 0.0f;
    m_dwellCooldownUntil = GetTickCount() + cfg.GetCooldownMs();
    m_lastActivation = SSButtonActivation::Dwell;
    ++s_fireGeneration; // REQ-F111: every other dwell in progress ends
    if( cfg.GetRearmOnLeave() || AlwaysRearm() ) // REQ-F95: dwell only; physical clicks never arm this
    {
      s_rearmForced = !cfg.GetRearmOnLeave(); // BTN-F83
      s_rearmAnchor = pt;
      ClientToScreen( m_hwnd, &s_rearmAnchor );
      s_rearmLastPointTick = GetTickCount();
      s_rearmPending = true;
    }
    InvalidateRect( m_hwnd, nullptr, FALSE );
    FireClick( m_hwnd );
    return;
  }

  m_dwellProgress = (float) elapsed / (float) total;
  InvalidateRect( m_hwnd, nullptr, FALSE );
}

// -------------------------------------------------------------------------
// Paint
// -------------------------------------------------------------------------

void SSButton::Paint( HWND hwnd )
{
  PAINTSTRUCT ps;
  HDC hdc = BeginPaint( hwnd, &ps );

  RECT rc;
  GetClientRect( hwnd, &rc );

  // Double-buffer to avoid flicker
  HDC     memDC = CreateCompatibleDC( hdc );
  HBITMAP memBmp = CreateCompatibleBitmap( hdc, rc.right, rc.bottom );
  HBITMAP oldBmp = (HBITMAP) SelectObject( memDC, memBmp );

  bool isEnabled = IsWindowEnabled( hwnd ) != FALSE;
  bool isFlat = ( m_style & BS_FLAT ) != 0;

  // ------------------------------------------------------------------
  // 0. Seed back-buffer with parent background so rounded corners
  //    show through rather than rendering as black.
  // ------------------------------------------------------------------
  if( m_config.borderStyle == SSButtonBorderStyle::Rounded )
  {
    HWND hwndParent = GetParent( hwnd );
    POINT ptOrg = { 0, 0 };
    MapWindowPoints( hwnd, hwndParent, &ptOrg, 1 );
    SetViewportOrgEx( memDC, -ptOrg.x, -ptOrg.y, nullptr );
    SendMessage( hwndParent, WM_ERASEBKGND, (WPARAM) memDC, 0 );
    SetViewportOrgEx( memDC, 0, 0, nullptr );
  }

  // ------------------------------------------------------------------
  // 1. Background
  // ------------------------------------------------------------------
  COLORREF c = ResolvedBgColor( isEnabled );
  HBRUSH br = CreateSolidBrush( c );
  if( m_config.borderStyle == SSButtonBorderStyle::Rounded )
  {
    SetBkMode( memDC, TRANSPARENT );
    HPEN hPen = CreatePen( PS_SOLID, 1, c );
    HPEN hOldPen = (HPEN) SelectObject( memDC, hPen );
    HBRUSH hOldBrush = (HBRUSH) SelectObject( memDC, br );
    RoundRect( memDC, rc.left, rc.top, rc.right, rc.bottom, m_config.cornerRadius * 2, m_config.cornerRadius * 2 );
    SelectObject( memDC, hOldBrush );
    SelectObject( memDC, hOldPen );
    DeleteObject( hPen );
  }
  else
    FillRect( memDC, &rc, br );
  DeleteObject( br );

  // ------------------------------------------------------------------
  // 2. Border
  // ------------------------------------------------------------------ 
  // Helper lambda to draw a rounded rect with a given pen colour
  auto OutlineRect = [&]( COLORREF outerLtColor, COLORREF outerRbColor, int l, int t, int r, int b, int d = 0, int penstyle = PS_SOLID )
    {
      HPEN outerRbPen = CreatePen( penstyle, 1, outerRbColor );
      HPEN oldPen = (HPEN) SelectObject( memDC, outerRbPen );
      MoveToEx( memDC, r + d - 1, t - d, nullptr );
      LineTo( memDC, r + d - 1, b + d - 1 );
      LineTo( memDC, l - d, b + d - 1 );
      LineTo( memDC, l - d, b + d - 1 - 1 );
      HPEN outerLtPen = CreatePen( penstyle, 1, outerLtColor );
      SelectObject( memDC, outerLtPen );
      LineTo( memDC, l - d, t - d );
      LineTo( memDC, r + d - 1, t - d );
      SelectObject( memDC, outerRbPen );
      LineTo( memDC, r + d - 1, t - d );
      SelectObject( memDC, oldPen );
      DeleteObject( outerRbPen );
      DeleteObject( outerLtPen );
    };

  auto OutlineRoundRect = [&]( COLORREF outerLtColor, COLORREF outerRbColor, int l, int t, int r, int b, int radius, int d = 0, int penstyle = PS_SOLID )
    {
      int rd = min( min( radius, ( b - t ) / 2 ), ( r - l ) / 2 ); // sanity check: radius should not exceed half of width or height
      rd += d; // allow caller to adjust radius for inner vs outer border
      HPEN outerRbPen = CreatePen( penstyle, 1, outerRbColor );
      HPEN oldPen = (HPEN) SelectObject( memDC, outerRbPen );
      MoveToEx( memDC, r + d - 1, t - d + rd, nullptr );
      AngleArc( memDC, r + d - 1 - rd, t - d + rd, rd, 0, 45 );
      MoveToEx( memDC, r + d - 1, t - d + rd, nullptr );
      LineTo( memDC, r + d - 1, b + d - rd );
      AngleArc( memDC, r + d - 1 - rd, b + d - 1 - rd, rd, 0, -90 );
      LineTo( memDC, l - d + rd, b + d - 1 );
      AngleArc( memDC, l - d + rd, b + d - 1 - rd, rd, 270, -45 );
      HPEN outerLtPen = CreatePen( penstyle, 1, outerLtColor );
      SelectObject( memDC, outerLtPen );
      AngleArc( memDC, l - d + rd, b + d - 1 - rd, rd, 225, -45 );
      LineTo( memDC, l - d, t - d + rd );
      AngleArc( memDC, l - d + rd, t - d + rd, rd, 180, -90 );
      LineTo( memDC, r + d - rd, t - d );
      AngleArc( memDC, r + d - 1 - rd, t - d + rd, rd, 90, -45 );
      SelectObject( memDC, oldPen );
      DeleteObject( outerRbPen );
      DeleteObject( outerLtPen );
    };

  if( m_config.borderWidth > 0 )
  {
    if( m_config.borderStyle == SSButtonBorderStyle::Rounded )
    {
      if( isFlat )
      {
        OutlineRoundRect( m_darkShadowBorderColor, m_darkShadowBorderColor, rc.left, rc.top, rc.right, rc.bottom, m_config.cornerRadius );
        if( m_config.borderWidth > 1 )
          OutlineRoundRect( m_highlightBorderColor, m_highlightBorderColor, rc.left, rc.top, rc.right, rc.bottom, m_config.cornerRadius, -1 );
      }
      else if( !m_pressed )
      {
        OutlineRoundRect( m_highlightBorderColor, m_darkShadowBorderColor, rc.left, rc.top, rc.right, rc.bottom, m_config.cornerRadius );
        if( m_config.borderWidth > 1 )
          OutlineRoundRect( m_lightBorderColor, m_shadowBorderColor, rc.left, rc.top, rc.right, rc.bottom, m_config.cornerRadius, -1 );
      }
      else
      {
        OutlineRoundRect( m_darkShadowBorderColor, m_highlightBorderColor, rc.left, rc.top, rc.right, rc.bottom, m_config.cornerRadius );
        if( m_config.borderWidth > 1 )
          OutlineRoundRect( m_shadowBorderColor, m_lightBorderColor, rc.left, rc.top, rc.right, rc.bottom, m_config.cornerRadius, -1 );
      }
    }
    else // Square
    {
      if( isFlat )
      {
        OutlineRect( m_darkShadowBorderColor, m_darkShadowBorderColor, rc.left, rc.top, rc.right, rc.bottom );
        if( m_config.borderWidth > 1 )
          OutlineRect( m_highlightBorderColor, m_highlightBorderColor, rc.left, rc.top, rc.right, rc.bottom, -1 );
      }
      else if( !m_pressed )
      {
        OutlineRect( m_highlightBorderColor, m_darkShadowBorderColor, rc.left, rc.top, rc.right, rc.bottom );
        if( m_config.borderWidth > 1 )
          OutlineRect( m_lightBorderColor, m_shadowBorderColor, rc.left, rc.top, rc.right, rc.bottom, -1 );
      }
      else
      {
        OutlineRect( m_darkShadowBorderColor, m_highlightBorderColor, rc.left, rc.top, rc.right, rc.bottom );
        if( m_config.borderWidth > 1 )
          OutlineRect( m_shadowBorderColor, m_lightBorderColor, rc.left, rc.top, rc.right, rc.bottom, -1 );
      }
    }
  }

  // ------------------------------------------------------------------
  // 3. Content rect (inset from border; shifted when pressed)
  // ------------------------------------------------------------------
  RECT contentRc = { rc.left + m_config.borderWidth, rc.top + m_config.borderWidth, rc.right - m_config.borderWidth, rc.bottom - m_config.borderWidth };
  if( m_pressed && m_config.borderStyle != SSButtonBorderStyle::Rounded )
    OffsetRect( &contentRc, 1, 1 );
  // BTN-F83: a subclass's mark (a checkbox's box) takes its space first.
  PaintMark( memDC, contentRc, isEnabled, ResolvedTextColor( isEnabled ) );

  // ------------------------------------------------------------------
  // 4. Icon / emoji (positioned per m_config.iconPosition)
  // ------------------------------------------------------------------
  bool hasIcon = ( m_config.iconType == SSButtonIconType::StandardIcon && ( m_hIcon || m_hImage ) )
    || ( m_config.iconType == SSButtonIconType::Emoji && !m_config.emoji.empty() );
  if( hasIcon )
  {
    // Auto-size (BTN-F30): a Left/Right icon takes the content height; a
    // Top/Bottom icon takes the content width but never more than the height
    // left over by one line of label, so a wide key cannot grow it over the
    // text; a centered icon uses the smaller content dimension.
    int autoSize;
    if( m_config.iconPosition == SSButtonIconPosition::Center )
      autoSize = min( contentRc.right - contentRc.left, contentRc.bottom - contentRc.top ) - 2 * ( m_config.iconPadding + m_config.borderWidth );
    else if( m_config.iconPosition == SSButtonIconPosition::Top ||
      m_config.iconPosition == SSButtonIconPosition::Bottom )
    {
      // Same label and font the label step below draws with.
      int labelLine = 0;
      const bool useDisplayLabel = !m_displayText.empty();
      if( !( useDisplayLabel ? m_displayText : m_text ).empty() )
      {
        HFONT measureFont = ( useDisplayLabel && m_hDisplayFont ) ? m_hDisplayFont : m_hExternalFont;
        HFONT oldMeasureFont = measureFont ? (HFONT) SelectObject( memDC, measureFont ) : nullptr;
        TEXTMETRIC tm;
        if( GetTextMetrics( memDC, &tm ) )
          labelLine = tm.tmHeight;
        if( oldMeasureFont ) SelectObject( memDC, oldMeasureFont );
      }
      autoSize = min( contentRc.right - contentRc.left, ( contentRc.bottom - contentRc.top ) - labelLine )
        - 2 * ( m_config.iconPadding + m_config.borderWidth );
    }
    else
      autoSize = ( contentRc.bottom - contentRc.top ) - 2 * ( m_config.iconPadding + m_config.borderWidth );

    int iconSize = m_config.iconSize > 0 ? m_config.iconSize : max( 0, autoSize );
    if( iconSize > 0 )
    {
      RECT iconRc;
      LayoutIconArea( m_config.iconPosition, iconSize, m_config.iconPadding, contentRc, iconRc );

      if( m_config.iconType == SSButtonIconType::StandardIcon )
      {
        if( m_hIcon )
        {
          // Center the square icon within iconRc (which may be wider/taller than iconSize).
          int iconX = iconRc.left + ( ( iconRc.right - iconRc.left ) - iconSize ) / 2;
          int iconY = iconRc.top + ( ( iconRc.bottom - iconRc.top ) - iconSize ) / 2;
          DrawIconEx( memDC, iconX, iconY, m_hIcon, iconSize, iconSize, 0, nullptr, DI_NORMAL );
        }
        else if( m_hImage && m_imageSize.cx > 0 && m_imageSize.cy > 0 )
        {
          // WIC-decoded image: aspect-fit into the square icon box (images are
          // often non-square, unlike .ico), centered; AlphaBlend scales the
          // pre-decoded premultiplied DIB — no per-paint decoding.
          int destW = iconSize, destH = iconSize;
          if( m_imageSize.cx >= m_imageSize.cy )
            destH = max( 1, MulDiv( iconSize, m_imageSize.cy, m_imageSize.cx ) );
          else
            destW = max( 1, MulDiv( iconSize, m_imageSize.cx, m_imageSize.cy ) );
          int iconX = iconRc.left + ( ( iconRc.right - iconRc.left ) - destW ) / 2;
          int iconY = iconRc.top + ( ( iconRc.bottom - iconRc.top ) - destH ) / 2;

          HDC srcDC = CreateCompatibleDC( memDC );
          if( srcDC )
          {
            HBITMAP oldSrcBmp = (HBITMAP) SelectObject( srcDC, m_hImage );
            BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
            AlphaBlend( memDC, iconX, iconY, destW, destH,
              srcDC, 0, 0, m_imageSize.cx, m_imageSize.cy, bf );
            SelectObject( srcDC, oldSrcBmp );
            DeleteDC( srcDC );
          }
        }
      }
      else
      {
        OffsetRect( &iconRc, 0, -2 ); // TODO: Ugly fudge to vertically center emoji; revisit when we have time to test and find out the real reason for the vertical misalignment. (The emoji is drawn with D2D, which is not pixel-perfect with GDI text.)
        DrawEmoji( memDC, iconRc, m_config.emoji, iconSize, isEnabled );
      }
    }
  }

  // ------------------------------------------------------------------
  // 5. Label text (BS_LEFT/RIGHT/CENTER + BS_TOP/BOTTOM/VCENTER honored)
  //    A centered icon suppresses the label ONLY under smart layout (no
  //    explicit BS_* alignment); an explicit text-layout keeps the label,
  //    drawn at that alignment over the centered icon.
  // ------------------------------------------------------------------
  bool smartLayout = ( m_style & ( BS_LEFT | BS_RIGHT | BS_TOP | BS_BOTTOM ) ) == 0;
  bool hideLabel = ( m_config.iconPosition == SSButtonIconPosition::Center && hasIcon && smartLayout );
  // A display text replaces the drawn label only; the window text stays the
  // accessible name (BTN-F47).
  const bool useDisplayText = !m_displayText.empty();
  const std::wstring & label = useDisplayText ? m_displayText : m_text;
  HFONT labelFont = ( useDisplayText && m_hDisplayFont ) ? m_hDisplayFont : m_hExternalFont;
  if( !label.empty() && !hideLabel )
  {
    HFONT oldFont = nullptr;
    if( labelFont ) oldFont = (HFONT) SelectObject( memDC, labelFont );

    SetTextColor( memDC, ResolvedTextColor( isEnabled ) );
    SetBkMode( memDC, TRANSPARENT );

    bool isMultiline = ( m_style & BS_MULTILINE ) != 0;
    UINT hDt = DT_CENTER, vDt = DT_VCENTER;
    ResolveLabelAlignment( m_style, hDt, vDt );

    if( isMultiline )
    {
      UINT dtFlags = DT_NOPREFIX | DT_WORDBREAK | hDt;
      // Measure to compute the vertical alignment offset for the wrapped block.
      RECT measureRc = contentRc;
      DrawText( memDC, label.c_str(), -1, &measureRc, dtFlags | DT_CALCRECT );
      int blockH = measureRc.bottom - measureRc.top;
      int availH = contentRc.bottom - contentRc.top;

      RECT drawRc = contentRc;
      switch( vDt )
      {
        case DT_TOP:    /* draw at top — no offset */               break;
        case DT_BOTTOM: drawRc.top += max( 0, availH - blockH );    break;
        case DT_VCENTER:
        default:        drawRc.top += max( 0, ( availH - blockH ) / 2 ); break;
      }
      DrawText( memDC, label.c_str(), -1, &drawRc, dtFlags );
    }
    else
    {
      UINT dtFlags = DT_NOPREFIX | DT_SINGLELINE | hDt | vDt;
      DrawText( memDC, label.c_str(), -1, &contentRc, dtFlags );
    }

    if( oldFont ) SelectObject( memDC, oldFont );
  }

  // ------------------------------------------------------------------
  // 6. Focus rectangle
  // ------------------------------------------------------------------
  if( m_focused && isEnabled )
  {
    // Use the resolved text color (never CLR_NONE) so CreatePen always gets a real color.
    COLORREF focusColor = ResolvedTextColor( isEnabled );
    if( m_config.borderStyle != SSButtonBorderStyle::Rounded )
    {
      OutlineRect( focusColor, focusColor,
        rc.left, rc.top, rc.right, rc.bottom,
        -m_config.borderWidth - 1, PS_DOT );
    }
    else
    {
      OutlineRoundRect( focusColor, focusColor,
        rc.left, rc.top, rc.right, rc.bottom,
        m_config.cornerRadius, -m_config.borderWidth - 1, PS_DOT );
    }
  }

  // ------------------------------------------------------------------
  // 7. Dwell-click progress bar (bottom edge), shown only while dwelling
  // ------------------------------------------------------------------
  if( m_dwellTimerId && m_dwellProgress > 0.0f )
  {
    RECT bar = DwellProgressRect( rc );
    int barW = bar.right - bar.left;
    if( barW > 0 )
    {
      RECT fill = bar;
      fill.right = bar.left + (int) ( barW * m_dwellProgress );
      HBRUSH fb = CreateSolidBrush( SSDwellConfig::Instance().GetProgressColor() );
      FillRect( memDC, &fill, fb );
      DeleteObject( fb );
    }
  }

  BitBlt( hdc, 0, 0, rc.right, rc.bottom, memDC, 0, 0, SRCCOPY );

  SelectObject( memDC, oldBmp );
  DeleteObject( memBmp );
  DeleteDC( memDC );

  EndPaint( hwnd, &ps );
}

void SSButton::ReleaseSharedResources()
{
  if( s_pTextFmt ) { s_pTextFmt->Release();       s_pTextFmt = nullptr; }
  ReleaseEmojiStaging();
  if( s_pDWriteFactory ) { s_pDWriteFactory->Release(); s_pDWriteFactory = nullptr; }
  if( s_pD2DFactory ) { s_pD2DFactory->Release();    s_pD2DFactory = nullptr; }
  if( s_pWICFactory ) { s_pWICFactory->Release();    s_pWICFactory = nullptr; }
  s_textFmtSize = 0.0f;
}

// -------------------------------------------------------------------------
// Window procedure
// -------------------------------------------------------------------------

LRESULT CALLBACK SSButton::WindowProc( HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam )
{
  SSButton * pThis = nullptr;

  if( uMsg == WM_CREATE )
  {
    CREATESTRUCT * pCreate = (CREATESTRUCT *) lParam;
    pThis = (SSButton *) pCreate->lpCreateParams;
    SetWindowLongPtr( hwnd, GWLP_USERDATA, (LONG_PTR) pThis );
    pThis->m_hwnd = hwnd;
  }
  else
  {
    pThis = (SSButton *) GetWindowLongPtr( hwnd, GWLP_USERDATA );
  }

  if( !pThis )
    return DefWindowProc( hwnd, uMsg, wParam, lParam );

  // BTN-F83: a subclass sees every message first.
  LRESULT handled = 0;
  if( pThis->HandleMessage( hwnd, uMsg, wParam, lParam, handled ) )
    return handled;

  switch( uMsg )
  {
    // ------------------------------------------------------------------
    // Drawing
    // ------------------------------------------------------------------
    case WM_PAINT:
      pThis->Paint( hwnd );
      return 0;

    case WM_ERASEBKGND:
      return 1; // all background work happens in WM_PAINT

      // ------------------------------------------------------------------
      // Font / text
      // ------------------------------------------------------------------
    case WM_SETFONT:
      pThis->m_hExternalFont = (HFONT) wParam;
      if( LOWORD( lParam ) ) InvalidateRect( hwnd, nullptr, TRUE );
      return 0;

    case WM_GETFONT:
      return (LRESULT) pThis->m_hExternalFont;

    case WM_SETTEXT:
    {
      // Clamped here too, so a direct SetWindowText on the HWND (bypassing
      // SSButton::SetText) cannot leave m_text unbounded for DrawText.
      pThis->m_text = ClampButtonText( lParam ? (LPCWSTR) lParam : L"" ); // null lParam is legal: empty text
      LRESULT r = DefWindowProc( hwnd, uMsg, wParam, lParam );
      InvalidateRect( hwnd, nullptr, TRUE );
      return r;
    }

    // ------------------------------------------------------------------
    // Style changes (e.g. SetWindowLongPtr to switch FLAT_BUTTON_STYLE)
    // ------------------------------------------------------------------
    case WM_STYLECHANGED:
      pThis->m_style = (DWORD) GetWindowLongPtr( hwnd, GWL_STYLE );
      pThis->m_exStyle = (DWORD) GetWindowLongPtr( hwnd, GWL_EXSTYLE );
      InvalidateRect( hwnd, nullptr, TRUE );
      return 0;

      // ------------------------------------------------------------------
      // Theme / system color change — refresh derived colors
      // ------------------------------------------------------------------
    case WM_SYSCOLORCHANGE:
    case WM_THEMECHANGED:
      if( pThis->m_config.bgType == SSButtonBackground::Default )
        pThis->SetSystemColors( pThis->m_config.textColorType == SSButtonTextColor::Default );
      InvalidateRect( hwnd, nullptr, TRUE );
      return 0;

      // ------------------------------------------------------------------
      // Enable / disable
      // ------------------------------------------------------------------
    case WM_ENABLE:
      if( !wParam )
      {
        pThis->CancelDwell(); // disabled buttons don't dwell
        pThis->EndMouseHold();
      }
      InvalidateRect( hwnd, nullptr, TRUE );
      return 0;

      // ------------------------------------------------------------------
      // Mouse interaction
      // ------------------------------------------------------------------
    case WM_MOUSEACTIVATE:
      // BTN-F95: leave the active window, and the focus in it, alone (the
      // input flyout stays open while its preview or Play is clicked).
      if( pThis->m_noActivate )
        return MA_NOACTIVATE;
      break;

    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
      if( IsWindowEnabled( hwnd ) )
      {
        SetCapture( hwnd );
        pThis->BeginPress();
      }
      return 0;

    case WM_LBUTTONUP:
      if( pThis->m_pressed )
      {
        POINT pt = { GET_X_LPARAM( lParam ), GET_Y_LPARAM( lParam ) };
        RECT  rc;
        GetClientRect( hwnd, &rc );
        pThis->EndPress( PtInRect( &rc, pt ) != FALSE );
      }
      return 0;

    case WM_CAPTURECHANGED:
      if( (HWND) lParam != hwnd )
      {
        pThis->EndMouseHold(); // BTN-F67
        pThis->m_pressed = false;
        InvalidateRect( hwnd, nullptr, FALSE );
      }
      return 0;

    case WM_MOUSEMOVE:
    {
      if( !pThis->m_trackMouse )
      {
        TRACKMOUSEEVENT tme = { sizeof( TRACKMOUSEEVENT ), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent( &tme );
        pThis->m_trackMouse = true;
        pThis->m_hovered = true;
        InvalidateRect( hwnd, nullptr, FALSE );
      }
      // The cursor drives dwell except in HidDwell: there only the gaze router
      // may start a dwell (§8.3).
      const SSDwellConfig & cfg = SSDwellConfig::Instance();
      if( cfg.GetActiveMode() != SSDwellMode::HidDwell )
      {
        POINT pt = { GET_X_LPARAM( lParam ), GET_Y_LPARAM( lParam ) };
        if( pThis->m_dwellAwaitMove )
        {
          POINT screenPt = pt;
          ClientToScreen( hwnd, &screenPt );
          if( screenPt.x == pThis->m_dwellArmPoint.x && screenPt.y == pThis->m_dwellArmPoint.y )
            return 0; // still where it rested when dwell was armed
          pThis->m_dwellAwaitMove = false;
        }
        pThis->OnDwellMouseMove( pt );
      }
      return 0;
    }

    case WM_MOUSELEAVE:
      pThis->m_trackMouse = false;
      pThis->m_hovered = false;
      if( !pThis->m_keyDown && !pThis->m_pointerDown ) pThis->m_pressed = false; // a finger's press is not the cursor's (BTN-F96)
      // REQ-F15 (since 2026-11-24): leaving no longer cancels a dwell at once;
      // the timer cancels it after the blink gap off the button. A held
      // button (REQ-F106/F107) still ends its hold here.
      if( pThis->m_dwellHeld ) pThis->CancelDwell();
      InvalidateRect( hwnd, nullptr, FALSE );
      return 0;

      // ------------------------------------------------------------------
      // Touch and pen (BTN-F96). On a button that watches the hold, the first
      // finger or the pen tip presses at contact and releases at lift, as the
      // left mouse button does. Left to Windows, the press would come only at
      // lift and a held finger or pen would become a right click. Everything
      // else (other buttons, a second finger, the pen's barrel button) still
      // goes to Windows.
      // ------------------------------------------------------------------
    case WM_POINTERDOWN:
    {
      const UINT32 id = GET_POINTERID_WPARAM( wParam );
      POINTER_INPUT_TYPE type = PT_POINTER;
      if( !pThis->m_pointerDown && IS_POINTER_PRIMARY_WPARAM( wParam ) && !IS_POINTER_SECONDBUTTON_WPARAM( wParam ) &&
          pThis->m_dwellRepeat != SSButtonDwellRepeat::Once && pThis->m_dwellRepeatMs > 0 && IsWindowEnabled( hwnd ) &&
          GetPointerType( id, &type ) && ( type == PT_TOUCH || type == PT_PEN ) )
      {
        pThis->m_pointerDown = true;
        pThis->m_pointerId = id;
        pThis->m_pointerPt = { GET_X_LPARAM( lParam ), GET_Y_LPARAM( lParam ) };
        pThis->BeginPress();
        return 0;
      }
      break;
    }

    case WM_POINTERUPDATE:
      if( pThis->m_pointerDown && GET_POINTERID_WPARAM( wParam ) == pThis->m_pointerId )
      {
        pThis->m_pointerPt = { GET_X_LPARAM( lParam ), GET_Y_LPARAM( lParam ) };
        return 0;
      }
      break;

    case WM_POINTERUP:
      if( pThis->m_pointerDown && GET_POINTERID_WPARAM( wParam ) == pThis->m_pointerId )
      {
        pThis->m_pointerDown = false;
        POINT pt = { GET_X_LPARAM( lParam ), GET_Y_LPARAM( lParam ) };
        ScreenToClient( hwnd, &pt );
        RECT rc;
        GetClientRect( hwnd, &rc );
        // A cancelled contact fires nothing.
        pThis->EndPress( !IS_POINTER_CANCELED_WPARAM( wParam ) && PtInRect( &rc, pt ) );
        return 0;
      }
      break;

    case WM_POINTERCAPTURECHANGED:
      // The contact went elsewhere: like a lost mouse capture, nothing fires.
      if( pThis->m_pointerDown && GET_POINTERID_WPARAM( wParam ) == pThis->m_pointerId )
      {
        pThis->m_pointerDown = false;
        pThis->EndPress( false );
        return 0;
      }
      break;

      // ------------------------------------------------------------------
      // Dwell-click timer (gaze activation)
      // ------------------------------------------------------------------
    case WM_TIMER:
      if( wParam == SSBUTTON_DWELL_TIMER_ID )
      {
        pThis->UpdateDwell();
        return 0;
      }
      if( wParam == SSBUTTON_HOLD_TIMER_ID )
      {
        pThis->UpdateMouseHold(); // BTN-F67
        return 0;
      }
      break;

      // ------------------------------------------------------------------
      // Keyboard interaction (Space / Enter activate the button)
      // ------------------------------------------------------------------
    case WM_KEYDOWN:
      if( ( wParam == VK_SPACE || wParam == VK_RETURN ) && !pThis->m_keyDown )
      {
        pThis->m_keyDown = true;
        pThis->m_pressed = true;
        InvalidateRect( hwnd, nullptr, FALSE );
        return 0;
      }
      // Forward function keys (F1-F24) to the parent (e.g. F3-F10 hotkeys in CategoryWindow).
      // Other keys (Tab, arrows, etc.) fall through to DefWindowProc / dialog manager.
      if( wParam >= VK_F1 && wParam <= VK_F24 )
      {
        HWND parent = GetParent( hwnd );
        if( parent ) SendMessage( parent, WM_KEYDOWN, wParam, lParam );
        return 0; // consumed: don't let DefWindowProc see it again
      }
      // Esc (BTN-F74). Inside a dialog DLGC_WANTALLKEYS keeps the dialog
      // manager from turning it into IDCANCEL, so do what it would do for a
      // standard button; elsewhere forward it like the F-keys, so a host such
      // as the Categories window can close on Esc while a button has focus.
      if( wParam == VK_ESCAPE )
      {
        HWND parent = GetParent( hwnd );
        if( parent )
        {
          wchar_t cls[16] = {};
          if( GetClassNameW( parent, cls, ARRAYSIZE( cls ) ) && wcscmp( cls, L"#32770" ) == 0 )
            SendMessage( parent, WM_COMMAND, MAKEWPARAM( IDCANCEL, BN_CLICKED ), 0 );
          else
            SendMessage( parent, WM_KEYDOWN, wParam, lParam );
        }
        return 0;
      }
      // Tab / Shift+Tab (BTN-F74): DLGC_WANTALLKEYS also keeps the dialog
      // manager from moving the focus, so move it here as it would.
      if( wParam == VK_TAB )
      {
        HWND parent = GetParent( hwnd );
        wchar_t cls[16] = {};
        if( parent && GetClassNameW( parent, cls, ARRAYSIZE( cls ) ) && wcscmp( cls, L"#32770" ) == 0 )
        {
          const BOOL previous = ( GetKeyState( VK_SHIFT ) & 0x8000 ) ? TRUE : FALSE;
          SendMessage( parent, WM_NEXTDLGCTL, (WPARAM) previous, FALSE );
          return 0;
        }
        break;
      }
      // Forward the paste chords (Ctrl+V / Shift+Insert) too, so a focused
      // button does not swallow a paste meant for the parent (BTN-F71).
      if( ( wParam == 'V' && ( GetKeyState( VK_CONTROL ) & 0x8000 ) ) ||
        ( wParam == VK_INSERT && ( GetKeyState( VK_SHIFT ) & 0x8000 ) ) )
      {
        HWND parent = GetParent( hwnd );
        if( parent ) SendMessage( parent, WM_KEYDOWN, wParam, lParam );
        return 0;
      }
      break;

    case WM_KEYUP:
      if( ( wParam == VK_SPACE || wParam == VK_RETURN ) && pThis->m_keyDown )
      {
        pThis->m_keyDown = false;
        pThis->m_pressed = false;
        InvalidateRect( hwnd, nullptr, FALSE );
        if( IsWindowEnabled( hwnd ) )
        {
          pThis->m_lastActivation = SSButtonActivation::Keyboard;
          pThis->FireClick( hwnd );
        }
      }
      break;

      // ------------------------------------------------------------------
      // Focus
      // ------------------------------------------------------------------
    case WM_SETFOCUS:
      pThis->m_focused = true;
      InvalidateRect( hwnd, nullptr, FALSE );
      break;

    case WM_KILLFOCUS:
      pThis->m_focused = false;
      pThis->m_pressed = false;
      pThis->m_keyDown = false;
      InvalidateRect( hwnd, nullptr, FALSE );
      break;

      // ------------------------------------------------------------------
      // Dialog / keyboard integration
      // ------------------------------------------------------------------
    case WM_GETDLGCODE:
      // DLGC_BUTTON: identify as a push button to the dialog manager.
      // DLGC_WANTALLKEYS: deliver all WM_KEYDOWN messages (incl. F-keys) so
      // the WM_KEYDOWN forwarder above sees them. We deliberately do NOT
      // claim DLGC_WANTTAB so Tab still navigates between siblings.
      return DLGC_BUTTON | DLGC_WANTALLKEYS;

      // ------------------------------------------------------------------
      // Cleanup
      // ------------------------------------------------------------------
    case WM_DESTROY:
      pThis->CancelDwell(); // kill the timer while the HWND is still valid
      pThis->EndMouseHold(); // BTN-F67: its timer too
      pThis->m_pointerDown = false; // BTN-F96
      if( s_gazeHoverHwnd == hwnd ) s_gazeHoverHwnd = nullptr; // BTN-F66: never point at a dead window
      // BTN-F97: a window made again from this object starts in its base colour.
      pThis->m_hovered = pThis->m_gazeHovered = pThis->m_trackMouse = false;
      pThis->m_pressed = pThis->m_keyDown = pThis->m_focused = false;
      pThis->m_hwnd = nullptr;
      break;
  }

  return DefWindowProc( hwnd, uMsg, wParam, lParam );
}
