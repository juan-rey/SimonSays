/*
   CategoryWindow.cpp: CategoryWindow class source file.

   Copyright 2025-2026 Juan Rey Saura

   This file is part of SimonSays – Simply Speak (Text-to-Speech Utility).

   This software is a copyrighted work licensed under the Open Software License version 3.0
   Please consult the file "LICENSE" for details.
*/
#include "CategoryWindow.h"
#include "utils.h"
#include "resource.h"
#include <dwmapi.h>
#include <windowsx.h> // GET_X_LPARAM / GET_Y_LPARAM
#pragma comment(lib, "dwmapi.lib")

struct EditDialogContext
{
  std::wstring * text;
  std::wstring language;
  bool isCategory;
  bool add;
};

// NORMAL_BUTTON_STYLE / FLAT_BUTTON_STYLE live in CategoryWindow.h (needed for
// member defaults); styled boards OR the BS_* alignment flags on top of them.
#define MAX_ZOOM_FACTOR 2.0f
#define MIN_ZOOM_FACTOR 0.5f
#define ZOOM_STEP 0.1f
#define MAX_SAVED_ZOOM_FACTOR 1.5f
#define MIN_SAVED_ZOOM_FACTOR 0.8f

// Auto-resize heuristics: the window will not exceed these fractions of the desktop
#define MAX_DESKTOP_WIDTH_USAGE 0.6f
#define MAX_DESKTOP_HEIGHT_USAGE 0.85f
#define DESIRED_WIDTH_RATIO 0.6f
#define DESIRED_HEIGHT_RATIO 0.85f

// Applies an icon string to a button. Heuristic: a dot ⇒ file path (only the
// supported icon formats — .ico/.png/.jpg/.jpeg, see HasSupportedIconExt —
// are rendered as an icon, anything else clears the icon); no dot ⇒ emoji.
// When `icon` is empty and `defaultIfEmpty` is true, falls back to whatever
// is already configured in `config`.
// File-scope helper (was previously a misleading `auto = [&]` lambda — the
// capture was unused because nothing is in scope at file level).
static void SetSSButtonIcon( SSButton & button, const std::wstring & icon,
  const SSButtonConfig & config, const  std::vector<std::wstring> & icoFileFolders, float zoomFactor, bool useFallback = true )
{
  if( !icon.empty() )
  {
    if( icon.find( L'.' ) != std::wstring::npos )
    {
      if( HasSupportedIconExt( icon ) )
      {
        std::wstring fullPath = icon;

        if( !FileExists( fullPath ) )
        {
          for( const auto & folder : icoFileFolders )
          {
            fullPath = folder + L"\\" + icon;
            if( FileExists( fullPath ) )
            {
              break;
            }
            else
            {
              fullPath.clear();
            }
          }
        }

        if( fullPath.empty() )
        {
          button.NoIcon();
        }
        else
        {
          button.SetIcon( fullPath, (int) ( config.iconSize * zoomFactor ) );
        }
      }
      else
        button.NoIcon();
    }
    else
    {
      button.SetEmoji( icon, (int) ( config.iconSize * zoomFactor ) );
    }
    return;
  }

  if( !useFallback ) return;


  switch( config.iconType )
  {
    case SSButtonIconType::None:         button.NoIcon();                                       break;
    case SSButtonIconType::Emoji:        button.SetEmoji( config.emoji, config.iconSize );      break;
    case SSButtonIconType::StandardIcon:
    {
      if( HasSupportedIconExt( config.iconFileFullPath ) )
      {
        std::wstring fullPath = config.iconFileFullPath;

        if( !FileExists( fullPath ) )
        {
          for( const auto & folder : icoFileFolders )
          {
            fullPath = folder + L"\\" + config.iconFileFullPath;
            if( FileExists( fullPath ) )
            {
              break;
            }
            else
            {
              fullPath.clear();
            }
          }
        }

        if( fullPath.empty() )
        {
          button.NoIcon();
        }
        else
        {
          button.SetIcon( fullPath, (int) ( config.iconSize * zoomFactor ) );
        }
      }
      else
        button.NoIcon();
    }
    break;
  }
}

// ---------------------------------------------------------------------------
// Board & category style application (docs/specs/board-style.spec.md §6.5)
// ---------------------------------------------------------------------------

// Maps resolved style properties onto an SSButtonConfig. Colors switch the
// config to custom mode; when a background is styled with no text color
// anywhere in the cascade, a contrasting text color is derived (STY-F41).
static SSButtonConfig MakeButtonConfig( const StyleProps & props )
{
  SSButtonConfig cfg; // safe defaults; SSButtonConfig's own values are the % bases

  if( props.hasBackground )
  {
    cfg.bgType = SSButtonBackground::Color;
    cfg.bgColor = props.background;
  }
  if( props.hasTextColor )
  {
    cfg.textColorType = SSButtonTextColor::Custom;
    cfg.textColor = props.textColor;
  }
  else if( props.hasBackground )
  {
    cfg.textColorType = SSButtonTextColor::Custom;
    cfg.textColor = ContrastTextColorFor( props.background );
  }

  if( props.cornerRadius.set )
  {
    int radius = ResolveStyleSize( props.cornerRadius, cfg.cornerRadius, /*allowZero=*/true );
    cfg.borderStyle = ( radius > 0 ) ? SSButtonBorderStyle::Rounded : SSButtonBorderStyle::Square;
    if( radius > 0 ) cfg.cornerRadius = radius;
  }
  if( props.borderWidth.set )
    cfg.borderWidth = ResolveStyleSize( props.borderWidth, cfg.borderWidth, /*allowZero=*/true ); // SSButton clamps [0,2]
  if( props.iconSize.set )
    cfg.iconSize = ResolveStyleSize( props.iconSize, SSBUTTON_ICON_DEFAULT_SIZE, /*allowZero=*/true ); // 0 == auto

  switch( props.iconPosition )
  {
    case StyleIconPos::Left:   cfg.iconPosition = SSButtonIconPosition::Left;   break;
    case StyleIconPos::Right:  cfg.iconPosition = SSButtonIconPosition::Right;  break;
    case StyleIconPos::Top:    cfg.iconPosition = SSButtonIconPosition::Top;    break;
    case StyleIconPos::Bottom: cfg.iconPosition = SSButtonIconPosition::Bottom; break;
    case StyleIconPos::Center: cfg.iconPosition = SSButtonIconPosition::Center; break;
    default: break; // NotSet: keep default
  }

  return cfg;
}

// text-layout keywords -> BS_* alignment flags (STY-F22).
static DWORD AlignmentStyleFlags( const StyleProps & props )
{
  DWORD flags = 0;
  switch( props.textHAlign )
  {
    case StyleHAlign::Left:   flags |= BS_LEFT;   break;
    case StyleHAlign::Center: flags |= BS_CENTER; break;
    case StyleHAlign::Right:  flags |= BS_RIGHT;  break;
    default: break;
  }
  switch( props.textVAlign )
  {
    case StyleVAlign::Top:    flags |= BS_TOP;     break;
    case StyleVAlign::Middle: flags |= BS_VCENTER; break;
    case StyleVAlign::Bottom: flags |= BS_BOTTOM;  break;
    default: break;
  }
  return flags;
}

CategoryWindow::CategoryWindow( MainWindow * mainWindow, bool savedWindowSize, bool minimizeWhenLosingFocus, bool autoResize )
  : m_hwnd( NULL ), m_hVerticalSeparatorL( NULL ), m_mainWindow( mainWindow ), m_rememberWindowSize( savedWindowSize ), m_minimizeWhenLosingFocus( minimizeWhenLosingFocus ), m_autoResize( autoResize )
{
  RebuildResourceSearchFolders();
}

void CategoryWindow::RebuildResourceSearchFolders()
{
  m_icoFileFolders.clear();
  auto pushUnique = [&]( const std::wstring & folder )
    {
      if( folder.empty() ) return;
      for( const auto & existing : m_icoFileFolders )
        if( _wcsicmp( existing.c_str(), folder.c_str() ) == 0 ) return;
      m_icoFileFolders.push_back( folder );
    };

  pushUnique( m_boardResourceFolder );
  pushUnique( GetDefaultResourceFolder() );
  pushUnique( GetAppDataCustomFolder( APP_NAME ) );
  if( GetWorkingDirectory() != GetExecutableDirectory() ) // avoid duplicates if both are the same
    m_icoFileFolders.push_back( GetWorkingDirectory() );
  pushUnique( GetShippedResourceFolder() );
  m_icoFileFolders.push_back( GetExecutableDirectory() );
}

CategoryWindow::~CategoryWindow()
{
  RegistryManager::SaveSelectedCategoryToRegistry( m_selectedCategoryIndex );

  if( m_rememberWindowSize )
  {
    RegistryManager::SaveZoomFactorToRegistry( m_zoom_factor );
    // The size the window was given, not the one it has (CAT-F41): a window
    // minimized from outside the app reports its minimized box, and one made
    // smaller for a smaller work area (TBR-F30) its smaller size; either
    // would open that small on the next start.
    if( m_hwnd && m_givenSize.cx > 0 && m_givenSize.cy > 0 )
      RegistryManager::SaveCategoryWindowSizeToRegistry( m_givenSize.cx, m_givenSize.cy );
  }

  if( m_backgroundBrush )
  {
    DeleteObject( m_backgroundBrush );
    m_backgroundBrush = NULL;
  }

  if( m_separatorBrush )
  {
    DeleteObject( m_separatorBrush );
    m_separatorBrush = NULL;
  }

  if( m_hDisplayTextFont )
  {
    DeleteObject( m_hDisplayTextFont );
    m_hDisplayTextFont = NULL;
  }

  if( m_hCategoryButtonFont )
  {
    DeleteObject( m_hCategoryButtonFont );
    m_hCategoryButtonFont = NULL;
  }

  if( m_hSelectedCategoryButtonFont )
  {
    DeleteObject( m_hSelectedCategoryButtonFont );
    m_hSelectedCategoryButtonFont = NULL;
  }

  if( m_hPhraseButtonFont )
  {
    DeleteObject( m_hPhraseButtonFont );
    m_hPhraseButtonFont = NULL;
  }

  if( m_hwnd )
  {
    DestroyWindow( m_hwnd );
  }
}

bool CategoryWindow::Create( HINSTANCE hInstance )
{
  int width = m_default_window_width;
  int height = m_default_window_height;
  m_hInstance = hInstance;

  // Cache the taskbar color once — used for class brush, instance brush, and text color.
  const COLORREF taskbarColor = GetTaskbarColor();
  m_textColor = ( GetRValue( taskbarColor ) < 128 ) ? RGB( 255, 255, 255 ) : RGB( 0, 0, 0 );

  // Class-bound brush: GDI gives ownership to the class on RegisterClass, but
  // on subsequent calls RegisterClass returns 0 (ERROR_CLASS_ALREADY_EXISTS)
  // and the new brush would leak. Skip recreating it if the class already exists.
  static bool s_classRegistered = false;
  if( !s_classRegistered )
  {
    WNDCLASS wc = {};
    wc.lpfnWndProc = CategoryWindow::WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CATEGORY_WINDOW_CLASS;
    wc.hbrBackground = CreateSolidBrush( taskbarColor ); // owned by class for the process lifetime
    wc.hCursor = LoadCursor( NULL, IDC_ARROW );
    if( !RegisterClass( &wc ) )
    {
      if( GetLastError() != ERROR_CLASS_ALREADY_EXISTS )
      {
        DeleteObject( wc.hbrBackground );
        return false;
      }
      DeleteObject( wc.hbrBackground ); // class is already registered with its own brush
    }
    s_classRegistered = true;
  }

  // The smallest window WM_GETMINMAXINFO allows at the smallest restorable
  // zoom. A saved size below it is not a size the user chose — earlier builds
  // saved the minimized box (e.g. "160x28") — so it falls back to the default
  // (CAT-F41).
  RECT minRect = { 0, 0,
    (int) ( ( m_category_button_margin * 2 + m_category_button_width ) * MIN_SAVED_ZOOM_FACTOR ),
    (int) ( ( m_category_button_margin * 2 + m_category_button_height ) * MIN_SAVED_ZOOM_FACTOR ) };
  AdjustWindowRectEx( &minRect, WS_POPUP | WS_THICKFRAME, FALSE, WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW );

  if( !m_rememberWindowSize || !RegistryManager::LoadCategoryWindowSizeFromRegistry( width, height ) ||
    width < minRect.right - minRect.left || height < minRect.bottom - minRect.top )
  {
    width = m_default_window_width;
    height = m_default_window_height;
  }
  // The size it is given; where the work area is smaller it is made smaller
  // only for as long (TBR-F30).
  m_givenSize = { width, height };
  // A size saved on a larger screen or another taskbar edge must still fit.
  const RECT & work = m_mainWindow->GetTaskbar().work;
  width = min( width, (int) ( work.right - work.left ) );
  height = min( height, (int) ( work.bottom - work.top ) );

  if( m_rememberWindowSize )
  {
    float temp_zoom_factor = RegistryManager::GetZoomFactorFromRegistry();
    if( temp_zoom_factor < MIN_ZOOM_FACTOR || temp_zoom_factor > MAX_ZOOM_FACTOR )
      temp_zoom_factor = 1.0f;
    m_zoom_factor = max( MIN_SAVED_ZOOM_FACTOR, min( MAX_SAVED_ZOOM_FACTOR, temp_zoom_factor ) );
  }

  const POINT pos = PositionNextToBar( width, height );
  DWORD style = WS_POPUP | WS_THICKFRAME | CS_DBLCLKS;
  m_hwnd = CreateWindowEx(
    WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
    CATEGORY_WINDOW_CLASS,
    L"SimonSays - Categories",
    style,
    pos.x, pos.y,
    width, height,
    NULL,
    NULL,
    hInstance,
    this
  );

  if( !m_hwnd )
  {
    return false;
  }

  m_backgroundBrush = CreateSolidBrush( taskbarColor );

  DWM_WINDOW_CORNER_PREFERENCE preference = DWMWCP_ROUND;
  DwmSetWindowAttribute( m_hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &preference, sizeof( preference ) );

  BOOL useDarkMode = ( GetRValue( taskbarColor ) > 128 ) ? FALSE : TRUE;
  DwmSetWindowAttribute( m_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDarkMode, sizeof( useDarkMode ) );
  DwmSetWindowAttribute( m_hwnd, DWMWA_CAPTION_COLOR, &taskbarColor, sizeof( taskbarColor ) );

  SetLayeredWindowAttributes( m_hwnd, 0, 239, LWA_ALPHA );

  // Accept .txt files dropped anywhere on the window, buttons included: the
  // shell walks up from the child under the cursor to this window (CAT-F54).
  DragAcceptFiles( m_hwnd, TRUE );

  if( !m_hSelectedCategoryButtonFont )
    m_hSelectedCategoryButtonFont = CreateStyledFont( m_boardStyle.categoryButtons, true );
  SendMessage( m_hwnd, WM_SETFONT, (WPARAM) m_hSelectedCategoryButtonFont, TRUE );

  // NOTE: deliberately do NOT ShowWindow here — caller (MainWindow) calls
  // UpdateCategories() afterward, which populates the buttons. Showing here
  // produced a brief flash of an empty window. Show() handles it instead.
  return true;
}

POINT CategoryWindow::PositionNextToBar( int width, int height ) const
{
  const TaskbarGeometry & taskbar = m_mainWindow->GetTaskbar();
  RECT bar = {};
  GetWindowRect( m_mainWindow->GetHwnd(), &bar );
  POINT pos;
  switch( taskbar.edge )
  {
    case ABE_TOP:   pos = { bar.left - 4, taskbar.taskbar.bottom }; break;
    case ABE_LEFT:  pos = { taskbar.taskbar.right, bar.top }; break;
    case ABE_RIGHT: pos = { taskbar.taskbar.left - width, bar.top }; break;
    default:        pos = { bar.left - 4, taskbar.taskbar.top - height }; break;
  }
  const RECT & work = taskbar.work;
  pos.x = max( (int) work.left, min( (int) pos.x, (int) work.right - width ) );
  pos.y = max( (int) work.top, min( (int) pos.y, (int) work.bottom - height ) );
  return pos;
}

void CategoryWindow::PlaceNextToBar( bool force, bool workChanged )
{
  if( !m_hwnd ) return;
  const bool keepDragged = m_movedByUser && !force;
  if( keepDragged && !workChanged ) return;
  m_movedByUser = keepDragged;
  // The normal (restored) rect, so a minimized window also comes back in the
  // right place; a tool window's placement is in screen coordinates.
  WINDOWPLACEMENT wp = { sizeof( WINDOWPLACEMENT ) };
  if( !GetWindowPlacement( m_hwnd, &wp ) ) return;
  int width = wp.rcNormalPosition.right - wp.rcNormalPosition.left;
  int height = wp.rcNormalPosition.bottom - wp.rcNormalPosition.top;
  // The size it was given, where the work area allows: another program's
  // strip along the taskbar's edge makes the window smaller for as long as it
  // is there, and the size comes back with the room (TBR-F30).
  const RECT & work = m_mainWindow->GetTaskbar().work;
  if( m_givenSize.cx > 0 && m_givenSize.cy > 0 )
  {
    width = m_givenSize.cx;
    height = m_givenSize.cy;
  }
  width = min( width, (int) ( work.right - work.left ) );
  height = min( height, (int) ( work.bottom - work.top ) );
  POINT pos;
  if( keepDragged )
  {
    pos.x = max( (int) work.left, min( (int) m_draggedTo.x, (int) work.right - width ) );
    pos.y = max( (int) work.top, min( (int) m_draggedTo.y, (int) work.bottom - height ) );
  }
  else
  {
    pos = PositionNextToBar( width, height );
  }
  if( IsIconic( m_hwnd ) )
  {
    SetRect( &wp.rcNormalPosition, pos.x, pos.y, pos.x + width, pos.y + height );
    SetWindowPlacement( m_hwnd, &wp );
  }
  else
  {
    SetWindowPos( m_hwnd, NULL, pos.x, pos.y, width, height, SWP_NOZORDER | SWP_NOACTIVATE );
  }
}

bool CategoryWindow::IsVisible()
{
  if( m_hwnd )
  {
    // A minimized window is not one the user can see: counting it as visible
    // made the Categories button hide it instead of bringing it back (CAT-F42).
    return IsWindowVisible( m_hwnd ) != FALSE && !IsIconic( m_hwnd );
  }
  return false;
}

void CategoryWindow::Show()
{
  if( m_hwnd )
  {
    // SW_SHOW leaves a minimized window minimized, so a window minimized from
    // outside the app (Win+M, a tool hiding windows) could never come back
    // from the Categories button (CAT-F42).
    ShowWindow( m_hwnd, IsIconic( m_hwnd ) ? SW_RESTORE : SW_SHOW );
    //UpdateWindow( m_hwnd );
    //SetForegroundWindow( m_hwnd );

    if( m_selectedCategoryIndex >= 0 && m_selectedCategoryIndex < (int) m_categoryButtons.size() )
    {
      m_categoryButtons[m_selectedCategoryIndex].SetFocus();
    }
  }
}

void CategoryWindow::Hide()
{
  if( m_hwnd )
  {
    ShowWindow( m_hwnd, SW_HIDE );
  }
}

void CategoryWindow::UpdateCategories( const std::vector<Category> & categories, std::wstring language, int selectedCategory, const std::wstring & boardStyle )
{
  SendMessage( m_hwnd, WM_SETREDRAW, FALSE, 0 );
  if( selectedCategory < 0 || selectedCategory >= (int) categories.size() )
  {
    selectedCategory = 0;
  }
  m_language = language;
  m_boardStyleRaw = boardStyle;
  if( m_zoom_factor != 1.0f && m_categories.size() > 0 ) // it is not the first time here and zoom may be unpleasant, so reset the zoom factor to 1.0f
  {
    m_zoom_factor = 1.0f;
    SafeTextResize();
  }
  m_categories = categories;
  m_rtlLayout = IsLanguageRTL( m_language );
  ApplyBoardStyle(); // parse the board style and refresh colors/metrics/fonts before (re)creating buttons
  m_display_text_size = GetTextDimensions( m_hDisplayText ? m_hDisplayText : m_hwnd, EffectiveDisplayText().c_str() );
  CreateCategoryButtons(); // creates/refreshes m_hDisplayText with the effective caption text
  OnCategorySelected( selectedCategory );
  if( m_autoResize )
  {
    AutoResizeWindow();
  }
  SendMessage( m_hwnd, WM_SETREDRAW, TRUE, 0 );
  if( IsVisible() )
    RedrawWindow( m_hwnd, NULL, NULL, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW );
  else
    ShowWindow( m_hwnd, SW_SHOW );
  UpdateButtonIcons();
}

void CategoryWindow::LayoutCalcs()
{
  if( !m_hwnd ) return;

  // Placeholder for layout calculations
  RECT rect;
  GetClientRect( m_hwnd, &rect );

  m_categories_per_row = min( ( rect.right - real_category_button_margin() ) / ( real_category_button_width() + real_category_button_margin() ), (int) m_categories.size() );
  if( m_categories_per_row < 1 ) m_categories_per_row = 1;
  m_free_inner_category_buttons_margin = ( m_categories_per_row < 2 ) ? 0 : ( rect.right - ( m_categories_per_row * ( real_category_button_width() + real_category_button_margin() ) ) - real_category_button_margin() ) / ( m_categories_per_row - 1 );

  //m_display_text_size = GetTextDimensions( m_hDisplayText ? m_hDisplayText : m_hwnd, GetLocalizedString( CATEGORY_SHORTCUTS_TEXT_ID, m_language ) );
  m_vertical_separator_width = ( rect.right - 4 * real_category_button_margin() - m_display_text_size.cx ) / 2;
  m_vertical_separator_y = real_category_button_margin() + ( CEILING_DIV( m_categories.size(), m_categories_per_row ) * ( real_category_button_height() + real_category_button_margin() ) );
  m_display_text_x = real_category_button_margin() * 2 + m_vertical_separator_width;
  m_display_text_y = m_vertical_separator_y - ( m_display_text_size.cy / 2 );

  m_phrase_buttons_start_y = ( 2 * real_category_button_margin() ) + 2 + ( CEILING_DIV( m_categories.size(), m_categories_per_row ) * ( real_category_button_height() + real_category_button_margin() ) );
  int max_category_phrases_count = 0;
  for( const auto & category : m_categories )
  {
    if( (int) category.phrases.size() > max_category_phrases_count )
      max_category_phrases_count = (int) category.phrases.size();
  }
  m_phrases_per_row = min( ( rect.right - real_phrase_button_margin() ) / ( real_phrase_button_width() + real_phrase_button_margin() ), max_category_phrases_count );
  if( m_phrases_per_row < 1 ) m_phrases_per_row = 1;
  m_free_inner_phrase_buttons_margin = ( m_phrases_per_row < 2 ) ? 0 : ( rect.right - ( m_phrases_per_row * ( real_phrase_button_width() + real_phrase_button_margin() ) ) - real_phrase_button_margin() ) / ( m_phrases_per_row - 1 );

}

StyleProps CategoryWindow::PhrasePropsForCategory( int categoryIndex ) const
{
  StyleProps props = m_boardStyle.phraseButtons;

  if( categoryIndex >= 0 && categoryIndex < (int) m_categories.size() && !m_categories[categoryIndex].style.empty() )
  {
    CategoryStyle categoryStyle;
    ParseCategoryStyleList( m_categories[categoryIndex].style, categoryStyle );

    // STY-F12: the category's own-button colors flow to its phrase buttons
    // before the category's explicit phrase-* overrides are applied.
    StyleProps colorFlow;
    colorFlow.background = categoryStyle.ownButton.background;
    colorFlow.hasBackground = categoryStyle.ownButton.hasBackground;
    colorFlow.textColor = categoryStyle.ownButton.textColor;
    colorFlow.hasTextColor = categoryStyle.ownButton.hasTextColor;
    props = ResolveEffectiveStyle( props, colorFlow );
    props = ResolveEffectiveStyle( props, categoryStyle.phraseButtons );
  }

  return props;
}

SSButtonConfig CategoryWindow::CategoryButtonConfigFor( size_t categoryIndex ) const
{
  StyleProps props = m_boardStyle.categoryButtons;

  if( categoryIndex < m_categories.size() && !m_categories[categoryIndex].style.empty() )
  {
    CategoryStyle categoryStyle;
    ParseCategoryStyleList( m_categories[categoryIndex].style, categoryStyle );
    props = ResolveEffectiveStyle( props, categoryStyle.ownButton ); // colors only (STY-F30)
  }

  return MakeButtonConfig( props );
}

HFONT CategoryWindow::CreateStyledFont( const StyleProps & props, bool bold ) const
{
  NONCLIENTMETRICS ncm = {};
  ncm.cbSize = sizeof( NONCLIENTMETRICS );
  SystemParametersInfo( SPI_GETNONCLIENTMETRICS, ncm.cbSize, &ncm, 0 );
  LOGFONT lf = ncm.lfMessageFont;

  if( props.fontSize.set )
  {
    int defaultPx = ( lf.lfHeight < 0 ) ? -lf.lfHeight : lf.lfHeight;
    int px = props.fontSize.isPercent ? MulDiv( defaultPx, props.fontSize.value, 100 ) : props.fontSize.value;
    if( px > 0 ) lf.lfHeight = -px; // absolute font-size is pixels (STY-F45)
  }
  if( !props.fontName.empty() )
    wcsncpy_s( lf.lfFaceName, props.fontName.c_str(), _TRUNCATE );

  // text-weight overrides the message-font weight; a bold context (the selected
  // category marker) never drops below bold so selection stays visible (STY-F55).
  LONG weight = ( props.textWeight != 0 ) ? props.textWeight : lf.lfWeight;
  if( bold )
    weight = max( weight, FW_BOLD );
  lf.lfWeight = weight;

  lf.lfHeight = (LONG) ( lf.lfHeight * m_zoom_factor );
  lf.lfWidth = (LONG) ( lf.lfWidth * m_zoom_factor );

  return CreateFontIndirect( &lf );
}

std::wstring CategoryWindow::EffectiveDisplayText() const
{
  if( !m_boardStyle.window.caption.empty() )
    return m_boardStyle.window.caption;
  return GetLocalizedString( CATEGORY_SHORTCUTS_TEXT_ID, m_language );
}

void CategoryWindow::UpdatePhraseMetricsForCategory( int categoryIndex )
{
  StyleProps props = PhrasePropsForCategory( categoryIndex );

  m_phrase_button_width = ResolveStyleSize( props.width, PHRASE_BUTTON_WIDTH );
  m_phrase_button_height = ResolveStyleSize( props.height, PHRASE_BUTTON_HEIGHT );
  m_phrase_button_margin = ResolveStyleSize( props.margin, PHRASE_BUTTON_MARGIN, /*allowZero=*/true );
  m_phraseButtonConfig = MakeButtonConfig( props );
  m_phraseButtonStyle = NORMAL_BUTTON_STYLE | AlignmentStyleFlags( props );

  HFONT newPhraseFont = CreateStyledFont( props, false );
  for( auto & button : m_phraseButtons )
    button.SetFont( newPhraseFont, false );
  if( m_hPhraseButtonFont )
    DeleteObject( m_hPhraseButtonFont );
  m_hPhraseButtonFont = newPhraseFont;
}

void CategoryWindow::RebuildFonts()
{
  HFONT newCategoryFont = CreateStyledFont( m_boardStyle.categoryButtons, false );
  HFONT newSelectedFont = CreateStyledFont( m_boardStyle.categoryButtons, true );
  HFONT newDisplayFont = CreateStyledFont( m_boardStyle.window, true );

  size_t count = min( m_categoryButtons.size(), m_categories.size() );
  for( size_t i = 0; i < count; ++i )
    m_categoryButtons[i].SetFont( ( m_selectedCategoryIndex == (int) i ) ? newSelectedFont : newCategoryFont, false );

  if( m_hDisplayText )
    SendMessage( m_hDisplayText, WM_SETFONT, (WPARAM) newDisplayFont, TRUE );
  if( m_hwnd )
    SendMessage( m_hwnd, WM_SETFONT, (WPARAM) newDisplayFont, TRUE );
  m_display_text_size = GetTextDimensions( m_hDisplayText ? m_hDisplayText : m_hwnd, EffectiveDisplayText().c_str() );

  if( m_hCategoryButtonFont ) DeleteObject( m_hCategoryButtonFont );
  m_hCategoryButtonFont = newCategoryFont;
  if( m_hSelectedCategoryButtonFont ) DeleteObject( m_hSelectedCategoryButtonFont );
  m_hSelectedCategoryButtonFont = newSelectedFont;
  if( m_hDisplayTextFont ) DeleteObject( m_hDisplayTextFont );
  m_hDisplayTextFont = newDisplayFont;

  UpdatePhraseMetricsForCategory( m_selectedCategoryIndex ); // phrase font + metrics follow the selected category
}

void CategoryWindow::UpdateSeparatorStyles()
{
  // Styled separators are plain statics filled via WM_CTLCOLORSTATIC with the
  // separator brush; unstyled ones keep the etched system look (STY-F42).
  const DWORD style = WS_CHILD | WS_VISIBLE | ( m_separatorBrush ? 0 : SS_ETCHEDHORZ );
  if( m_hVerticalSeparatorL )
  {
    SetWindowLongPtr( m_hVerticalSeparatorL, GWL_STYLE, (LONG_PTR) style );
    InvalidateRect( m_hVerticalSeparatorL, NULL, TRUE );
  }
  if( m_hVerticalSeparatorR )
  {
    SetWindowLongPtr( m_hVerticalSeparatorR, GWL_STYLE, (LONG_PTR) style );
    InvalidateRect( m_hVerticalSeparatorR, NULL, TRUE );
  }
}

void CategoryWindow::ApplyBoardStyle()
{
  m_boardStyle = BoardStyle();
  ParseBoardStyleList( m_boardStyleRaw, m_boardStyle );

  // Window colors: styled background wins over the taskbar color (STY-F40/F41).
  const COLORREF taskbarColor = GetTaskbarColor();
  const bool styledBg = m_boardStyle.window.hasBackground;
  m_effectiveBgColor = styledBg ? m_boardStyle.window.background : taskbarColor;

  if( m_boardStyle.window.hasTextColor )
    m_textColor = m_boardStyle.window.textColor;
  else if( styledBg )
    m_textColor = ContrastTextColorFor( m_effectiveBgColor );
  else
    m_textColor = ( GetRValue( taskbarColor ) < 128 ) ? RGB( 255, 255, 255 ) : RGB( 0, 0, 0 );

  if( m_backgroundBrush )
    DeleteObject( m_backgroundBrush );
  m_backgroundBrush = CreateSolidBrush( m_effectiveBgColor );

  if( m_separatorBrush )
  {
    DeleteObject( m_separatorBrush );
    m_separatorBrush = NULL;
  }
  if( m_boardStyle.window.hasSeparatorColor )
    m_separatorBrush = CreateSolidBrush( m_boardStyle.window.separatorColor );
  UpdateSeparatorStyles();

  if( m_hwnd )
  {
    // Keep the original taskbar-based rule when unstyled; luminance otherwise.
    BOOL useDarkMode = styledBg
      ? ( ( ContrastTextColorFor( m_effectiveBgColor ) == RGB( 255, 255, 255 ) ) ? TRUE : FALSE )
      : ( ( GetRValue( taskbarColor ) > 128 ) ? FALSE : TRUE );
    DwmSetWindowAttribute( m_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDarkMode, sizeof( useDarkMode ) );
    DwmSetWindowAttribute( m_hwnd, DWMWA_CAPTION_COLOR, &m_effectiveBgColor, sizeof( m_effectiveBgColor ) );
  }

  // Category-button metrics/config/styles; zoom is applied later in real_*().
  m_category_button_width = ResolveStyleSize( m_boardStyle.categoryButtons.width, CATEGORY_BUTTON_WIDTH );
  m_category_button_height = ResolveStyleSize( m_boardStyle.categoryButtons.height, CATEGORY_BUTTON_HEIGHT );
  m_category_button_margin = ResolveStyleSize( m_boardStyle.categoryButtons.margin, CATEGORY_BUTTON_MARGIN, /*allowZero=*/true );
  m_categoryButtonConfig = MakeButtonConfig( m_boardStyle.categoryButtons );
  m_categoryButtonStyle = NORMAL_BUTTON_STYLE | AlignmentStyleFlags( m_boardStyle.categoryButtons );

  // Board resource subfolder (title-derived): first lookup location for this
  // board's icons; pushed to the playback engine for its audio lookup too.
  m_boardResourceFolder = GetBoardResourceFolder( m_boardStyleRaw );
  RebuildResourceSearchFolders();
  if( m_mainWindow )
    m_mainWindow->OnBoardResourceFolderChanged( m_boardResourceFolder );

  RebuildFonts(); // also refreshes phrase metrics/config/font for the selected category
}

void CategoryWindow::RefreshLayout()
{
  if( !m_hwnd ) return;

  LayoutCalcs();

  int row = 0;
  int col = 0;
  int x = 0;
  int y = 0;
  for( size_t i = 0; i < m_categoryButtons.size(); i++ )
  {
    row = i / m_categories_per_row;
    col = i % m_categories_per_row;

    if( m_rtlLayout )
    {
      col = ( m_categories_per_row - 1 ) - col;
    }

    x = real_category_button_margin() + col * ( real_category_button_width() + real_category_button_margin() + m_free_inner_category_buttons_margin );
    y = real_category_button_margin() + row * ( real_category_button_height() + real_category_button_margin() );

    m_categoryButtons[i].SetPos( x, y, real_category_button_width(), real_category_button_height() );
  }

  SetWindowPos( m_hVerticalSeparatorL, NULL,
    real_category_button_margin(),
    m_vertical_separator_y - 1,
    m_vertical_separator_width,
    2,
    SWP_NOZORDER | SWP_NOACTIVATE );

  SetWindowPos( m_hDisplayText, NULL,
    m_display_text_x,
    m_display_text_y,
    m_display_text_size.cx,
    m_display_text_size.cy,
    SWP_NOZORDER | SWP_NOACTIVATE );

  SetWindowPos( m_hVerticalSeparatorR, NULL,
    real_category_button_margin() * 3 + m_vertical_separator_width + m_display_text_size.cx,
    m_vertical_separator_y - 1,
    m_vertical_separator_width,
    2,
    SWP_NOZORDER | SWP_NOACTIVATE );

  if( m_selectedCategoryIndex >= 0 && m_selectedCategoryIndex < (int) m_categories.size() )
  {
    for( size_t i = 0; i < m_phraseButtons.size(); i++ )
    {
      row = i / m_phrases_per_row;
      col = i % m_phrases_per_row;

      if( m_rtlLayout )
      {
        col = ( m_phrases_per_row - 1 ) - col;
      }

      x = real_phrase_button_margin() + col * ( real_phrase_button_width() + real_phrase_button_margin() + m_free_inner_phrase_buttons_margin );
      y = m_phrase_buttons_start_y + row * ( real_phrase_button_height() + real_phrase_button_margin() );

      m_phraseButtons[i].SetPos( x, y, real_phrase_button_width(), real_phrase_button_height() );
    }
  }

  RedrawWindow( m_hwnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW );
}

void CategoryWindow::AutoResizeWindow()
{
  if( !m_hwnd ) return;

  RECT rc, desk;
  GetClientRect( m_hwnd, &rc );
  int client_width = rc.right - rc.left;
  int client_height = rc.bottom - rc.top;
  GetWindowRect( m_hwnd, &rc );
  int current_width = rc.right - rc.left;
  int border_width = ( current_width - client_width ) / 2;
  int current_height = rc.bottom - rc.top;
  int border_height = ( current_height - client_height ) / 2;
  // Limits come from the work area, which leaves the taskbar out (CAT-F43).
  MONITORINFO mi = { sizeof( MONITORINFO ) };
  if( GetMonitorInfo( MonitorFromWindow( m_hwnd, MONITOR_DEFAULTTOPRIMARY ), &mi ) )
    desk = mi.rcWork;
  else
    desk = m_mainWindow->GetTaskbar().work;
  int max_allowed_width = (int) ( (float) ( desk.right - desk.left ) * MAX_DESKTOP_WIDTH_USAGE );
  int max_desired_width = max_allowed_width * DESIRED_WIDTH_RATIO;
  int max_allowed_height = (int) ( (float) ( desk.bottom - desk.top ) * MAX_DESKTOP_HEIGHT_USAGE );
  int max_desired_height = max_allowed_height * DESIRED_HEIGHT_RATIO;
  // The necessary width is the larger of the two button types (category vs phrase) plus margins.
  int necessary_width = max( ( ( m_categories_per_row * real_category_button_width() ) + ( ( m_categories_per_row + 2 ) * real_category_button_margin() ) ),
    ( ( m_phrases_per_row * real_phrase_button_width() ) + ( ( m_phrases_per_row + 2 ) * real_phrase_button_margin() ) ) ) + ( 2 * border_width );
  int new_width = min( necessary_width, max_allowed_width );
  int max_category_phrases_count = 0;
  for( const auto & category : m_categories )
  {
    if( (int) category.phrases.size() > max_category_phrases_count )
      max_category_phrases_count = (int) category.phrases.size();
  }
  // The necessary height is the sum of the category buttons, the vertical separator, and the phrase buttons, plus margins.         
  int necessary_height = m_phrase_buttons_start_y + ( CEILING_DIV( max_category_phrases_count, m_phrases_per_row ) * ( real_phrase_button_height() + real_phrase_button_margin() ) ) + ( 0 * real_phrase_button_margin() ) + ( 2 * border_height );
  int new_height = min( necessary_height, max_allowed_height );
  if( necessary_height > max_desired_height || necessary_width > max_desired_width )
  {
    int col_width = max( ( real_category_button_width() + real_category_button_margin() ), ( real_phrase_button_width() + real_phrase_button_margin() ) );
    int additional_columns = max( ( max_desired_width - necessary_width ) / col_width, 0 );
    if( !additional_columns && necessary_height > max_desired_height )
    {
      additional_columns = max( ( max_allowed_width - necessary_width ) / col_width, 0 );
    }
    if( additional_columns )
    {
      int max_additional_category_columns = max( m_categories.size() - m_categories_per_row, 0 );
      int max_additional_phrase_columns = max( max_category_phrases_count - m_phrases_per_row, 0 );
      additional_columns = min( additional_columns, max( max_additional_category_columns, max_additional_phrase_columns ) );
    }
    new_width = min( necessary_width + ( additional_columns * col_width ), max_allowed_width );
    int additional_rows = min( CEILING_DIV( max_category_phrases_count, m_phrases_per_row + additional_columns ) - CEILING_DIV( max_category_phrases_count, m_phrases_per_row ), 0 );
    int additional_category_rows = min( CEILING_DIV( (int) m_categories.size(), m_categories_per_row + additional_columns ) - CEILING_DIV( (int) m_categories.size(), m_categories_per_row ), 0 );
    new_height = min( necessary_height + ( additional_rows * ( real_phrase_button_height() + real_phrase_button_margin() ) ) + ( additional_category_rows * ( real_category_button_height() + real_category_button_margin() ) ), max_allowed_height );
  }
  // Auto-fit gives the window its size (TBR-F30), also when it already has it.
  m_givenSize = { new_width, new_height };
  if( current_width != new_width || current_height != new_height )
  {
    // Keep the edge that faces the taskbar in place (CAT-F43, taskbar.spec.md
    // TBR-F30): the window grows away from the taskbar.
    const UINT edge = m_mainWindow->GetTaskbar().edge;
    int x = ( edge == ABE_RIGHT ) ? rc.right - new_width : rc.left;
    int y = ( edge == ABE_BOTTOM ) ? rc.bottom - new_height : rc.top;
    x = max( (int) desk.left, min( x, (int) desk.right - new_width ) );
    y = max( (int) desk.top, min( y, (int) desk.bottom - new_height ) );
    SetWindowPos( m_hwnd, NULL, x, y, new_width, new_height, SWP_NOZORDER | SWP_NOACTIVATE );
    RefreshLayout();
  }
}

LRESULT CALLBACK CategoryWindow::WindowProc( HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam )
{
  CategoryWindow * pThis = nullptr;

  if( uMsg == WM_CREATE )
  {
    CREATESTRUCT * pCreate = (CREATESTRUCT *) lParam;
    pThis = (CategoryWindow *) pCreate->lpCreateParams;
    SetWindowLongPtr( hwnd, GWLP_USERDATA, (LONG_PTR) pThis );
  }
  else
  {
    pThis = (CategoryWindow *) GetWindowLongPtr( hwnd, GWLP_USERDATA );
  }

  if( pThis )
  {
    switch( uMsg )
    {
      case WM_COMMAND:
      {
        int wmId = LOWORD( wParam );
        int wmEvent = HIWORD( wParam );

        if( wmEvent == BN_CLICKED )
        {
          if( wmId >= 1000 && wmId < 2000 )
          {
            pThis->OnCategorySelected( wmId - 1000 );
            pThis->UpdatePhraseButtonIcons();
          }
          else if( wmId >= 2000 && wmId < 3000 )
          {
            pThis->OnPhraseSelected( wmId - 2000 );
          }
        }
      }
      break;

      case WM_SIZE: // Refresh layout on window resize
        pThis->RefreshLayout();
        break;

      case WM_KEYDOWN:
      {
        if( GetKeyState( VK_CONTROL ) & 0x8000 )
        {
          if( wParam == VK_OEM_PLUS || wParam == VK_ADD )
          {
            pThis->ZoomIn();
          }
          else if( wParam == VK_OEM_MINUS || wParam == VK_SUBTRACT )
          {
            pThis->ZoomOut();
          }
          else if( wParam == '0' )
          {
            // Ctrl + 0
            pThis->ResetZoom();
          }
          else if( wParam == VK_F4 )
          {
            pThis->EditBoardStyle();
          }
          else if( wParam == VK_F8 )
          {
            pThis->DeleteAllCategories();
          }
          else if( wParam == 'V' )
          {
            pThis->PasteClipboardAsPhrases(); // CAT-F52
          }
          break;
        }
        if( wParam == VK_INSERT && ( GetKeyState( VK_SHIFT ) & 0x8000 ) )
        {
          pThis->PasteClipboardAsPhrases(); // Shift+Insert, the other paste chord
          return 0;
        }
        switch( wParam )
        {
          case VK_ESCAPE:
          {
            ShowWindow( hwnd, SW_HIDE );
            pThis->m_mainWindow->OnCategoryWindowHidden();
            return 0;
          }
          case VK_F4:
          {
            pThis->EditLastSelection();
            return 0;
          }
          case VK_F5:
          {
            pThis->MoveSelection( IsLanguageRTL( pThis->m_language ) ? 1 : -1 );
            return 0;
          }
          case VK_F6:
          {
            pThis->MoveSelection( IsLanguageRTL( pThis->m_language ) ? -1 : 1 );
            return 0;
          }
          case VK_F7:
          {
            pThis->AddAfterSelection();
            return 0;
          }
          case VK_F8:
          {
            pThis->DeleteLastSelection();
            return 0;
          }
          case VK_F9:
          {
            pThis->ImportCategories();
            return 0;
          }
          case VK_F10:
          {
            pThis->ExportCategories();
            return 0;
          }
          case VK_F11:
          {
            pThis->ZoomOut();
            return 0;
          }
          case VK_F12:
          {
            pThis->ZoomIn();
            return 0;
          }
        }
      }
      break;

      case WM_GETMINMAXINFO: // Set minimum size for the window
      {
        MINMAXINFO * mmi = reinterpret_cast<MINMAXINFO *>( lParam );
        RECT minRect = { 0, 0,
          pThis->real_category_button_margin() * 2 + pThis->real_category_button_width(),
          pThis->real_category_button_margin() * 2 + pThis->real_category_button_height() };
        DWORD style = static_cast<DWORD>( GetWindowLongPtr( hwnd, GWL_STYLE ) );
        DWORD exStyle = static_cast<DWORD>( GetWindowLongPtr( hwnd, GWL_EXSTYLE ) );
        AdjustWindowRectEx( &minRect, style, FALSE, exStyle );
        mmi->ptMinTrackSize.x = minRect.right - minRect.left;
        mmi->ptMinTrackSize.y = minRect.bottom - minRect.top;
        return 0;
      }

      case WM_ENTERSIZEMOVE:
        GetWindowRect( hwnd, &pThis->m_sizeMoveStartRect );
        break;

      case WM_EXITSIZEMOVE:
      {
        // A drag (moved, same size) means the user chose where the window goes:
        // it stops following the bar for this session (taskbar.spec.md TBR-F30).
        // Resizing from the frame changes the size, so it does not count.
        RECT rc;
        const RECT & start = pThis->m_sizeMoveStartRect;
        if( GetWindowRect( hwnd, &rc ) )
        {
          const int width = rc.right - rc.left;
          const int height = rc.bottom - rc.top;
          const bool widthChanged = width != start.right - start.left;
          const bool heightChanged = height != start.bottom - start.top;
          if( ( rc.left != start.left || rc.top != start.top ) && !widthChanged && !heightChanged )
            pThis->m_movedByUser = true;
          // Resizing from the frame gives the window its size; a side left as
          // it was keeps the size given before, so a window made shorter for
          // a smaller work area still gets its height back when only its
          // width was changed (TBR-F30).
          if( widthChanged )
            pThis->m_givenSize.cx = width;
          if( heightChanged )
            pThis->m_givenSize.cy = height;
          if( pThis->m_movedByUser )
            pThis->m_draggedTo = { rc.left, rc.top };
        }
        break;
      }

      // Right-click anywhere (buttons pass it up; the background is a caption
      // hit, see WM_NCHITTEST) or Shift+F10 / the Menu key (CAT-F59).
      case WM_CONTEXTMENU:
      {
        if( !pThis->m_showContextMenu )
          break;
        POINT pt = { GET_X_LPARAM( lParam ), GET_Y_LPARAM( lParam ) };
        pThis->ShowContextMenu( pt, (HWND) wParam ); // wParam: the button right-clicked
        return 0;
      }

      // The background is a caption hit (WM_NCHITTEST below), and a right
      // click there never produces WM_CONTEXTMENU: open the menu on release.
      case WM_NCRBUTTONDOWN:
        if( pThis->m_showContextMenu && wParam == HTCAPTION )
          return 0;
        break;

      case WM_NCRBUTTONUP:
        if( pThis->m_showContextMenu && wParam == HTCAPTION )
        {
          POINT pt = { GET_X_LPARAM( lParam ), GET_Y_LPARAM( lParam ) };
          pThis->ShowContextMenu( pt, NULL ); // the background: no button
          return 0;
        }
        break;

      case WM_NCHITTEST: // Allow dragging the window from client area
      {
        LRESULT hit = DefWindowProc( hwnd, uMsg, wParam, lParam );
        if( hit == HTCLIENT )
        {
          return HTCAPTION;
        }
        return hit;
      }

      case WM_NCLBUTTONDBLCLK:
      case WM_LBUTTONDBLCLK:
      {
        pThis->AutoResizeWindow();
        return 0;
      }

      case WM_CLOSE:
        ShowWindow( hwnd, SW_HIDE );
        pThis->m_mainWindow->OnCategoryWindowHidden();
        return 0;

      case WM_DROPFILES: // .txt files dropped on the window (CAT-F54)
      {
        HDROP hDrop = (HDROP) wParam;
        pThis->AddCategoriesFromDroppedFiles( hDrop );
        DragFinish( hDrop );
        return 0;
      }

      case WM_DESTROY:
        pThis->m_hwnd = NULL;
        break;

      case WM_ACTIVATE:
        if( LOWORD( wParam ) == WA_INACTIVE )
        {
          if( pThis->m_minimizeWhenLosingFocus )
          {
            HWND hOtherWnd = (HWND) lParam;

            if( hOtherWnd != NULL )
            {
              DWORD myProcessId = GetCurrentProcessId();
              DWORD otherProcessId = 0;

              GetWindowThreadProcessId( hOtherWnd, &otherProcessId );

              if( myProcessId != otherProcessId )
              {
                ShowWindow( hwnd, SW_HIDE );
                pThis->m_mainWindow->OnCategoryWindowHidden();
              }
            }
            else
            {
              ShowWindow( hwnd, SW_HIDE );
              pThis->m_mainWindow->OnCategoryWindowHidden();
            }
          }
        }
        break;

        // Paint the client background with the effective board color so styled
        // backgrounds work and SSButton rounded corners seed correctly (STY-F40).
      case WM_ERASEBKGND:
      {
        if( !pThis->m_backgroundBrush ) break; // pre-Create(): let the class brush handle it
        HDC hdc = (HDC) wParam;
        RECT rc;
        GetClientRect( hwnd, &rc );
        FillRect( hdc, &rc, pThis->m_backgroundBrush );
        return 1;
      }

      case WM_CTLCOLORSTATIC:
      {
        HWND hCtl = (HWND) lParam;
        if( pThis->m_separatorBrush &&
          ( hCtl == pThis->m_hVerticalSeparatorL || hCtl == pThis->m_hVerticalSeparatorR ) )
        {
          return (INT_PTR) pThis->m_separatorBrush; // styled separator bars (STY-F42)
        }
        HDC hdcStatic = (HDC) wParam;
        SetTextColor( hdcStatic, pThis->m_textColor );
        SetBkMode( hdcStatic, TRANSPARENT );
        return (INT_PTR) pThis->m_backgroundBrush;
      }

      // Theme / system color changed — re-apply the board style, which keeps a
      // styled background and falls back to the taskbar color otherwise.
      case WM_SYSCOLORCHANGE:
      case WM_THEMECHANGED:
      {
        pThis->ApplyBoardStyle();
        RedrawWindow( hwnd, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW );
        return 0;
      }

      default:
        return DefWindowProc( hwnd, uMsg, wParam, lParam );
    }
  }

  return DefWindowProc( hwnd, uMsg, wParam, lParam );
}

void CategoryWindow::CreateCategoryButtons()
{
  m_categoryButtons.clear();

  if( !m_hCategoryButtonFont )
    m_hCategoryButtonFont = CreateStyledFont( m_boardStyle.categoryButtons, false );

  if( !m_hSelectedCategoryButtonFont )
    m_hSelectedCategoryButtonFont = CreateStyledFont( m_boardStyle.categoryButtons, true );

  if( !m_hDisplayTextFont )
    m_hDisplayTextFont = CreateStyledFont( m_boardStyle.window, true );

  LayoutCalcs();

  int row = 0;
  int col = 0;
  int x = 0;
  int y = 0;

  for( size_t i = 0; i < m_categories.size(); i++ )
  {
    row = i / m_categories_per_row;
    col = i % m_categories_per_row;

    if( m_rtlLayout )
    {
      col = ( m_categories_per_row - 1 ) - col;
    }

    x = real_category_button_margin() + col * ( real_category_button_width() + real_category_button_margin() + m_free_inner_category_buttons_margin );
    y = real_category_button_margin() + row * ( real_category_button_height() + real_category_button_margin() );
    m_categoryButtons.emplace_back( SSButton() );
    if( !m_categoryButtons.back().Create( m_hwnd, m_hInstance, 1000 + i,
      m_categories[i].name,
      x, y, real_category_button_width(), real_category_button_height(),
      m_categoryButtonStyle,
      m_rtlLayout ? ( WS_EX_LAYOUTRTL | WS_EX_RTLREADING ) : 0,
      CategoryButtonConfigFor( i ) ) )
    {
      OutputDebugStringW( ( L"[CategoryWindow] category button " + std::to_wstring( i ) + L" could not be created\n" ).c_str() );
    }
    m_categoryButtons.back().SetFont( m_hCategoryButtonFont );
    // move icon setting afterward (UpdateButtonIcons) to avoid painting delay when creating the button
    // SetSSButtonIcon( m_categoryButtons.back(), m_categories[i].icon, m_buttonConfig, false );
  }


  if( !m_hDisplayText )
  {
    m_hDisplayText = CreateWindowEx(
      WS_EX_TRANSPARENT,
      L"STATIC",
      EffectiveDisplayText().c_str(),
      WS_CHILD | WS_VISIBLE | SS_CENTER,
      m_display_text_x,
      m_display_text_y,
      m_display_text_size.cx,
      m_display_text_size.cy,
      m_hwnd,
      NULL,
      m_hInstance,
      NULL
    );

    SendMessage( m_hDisplayText, WM_SETFONT, (WPARAM) m_hDisplayTextFont, TRUE );
  }
  else
  {
    // Refresh the strip text too: a board style change can swap the caption
    // (or revert to the shortcuts hint) without going through UpdateCategories.
    SetWindowText( m_hDisplayText, EffectiveDisplayText().c_str() );
    SetWindowPos( m_hDisplayText, NULL,
      m_display_text_x,
      m_display_text_y,
      m_display_text_size.cx,
      m_display_text_size.cy,
      SWP_NOZORDER | SWP_NOACTIVATE );
  }

  if( !m_hVerticalSeparatorL )
  {
    m_hVerticalSeparatorL = CreateWindowEx(
      0,
      L"STATIC",
      NULL,
      WS_CHILD | WS_VISIBLE | ( m_separatorBrush ? 0 : SS_ETCHEDHORZ ),
      real_category_button_margin(), m_vertical_separator_y - 1, m_vertical_separator_width, 2,
      m_hwnd,
      NULL,
      m_hInstance,
      NULL
    );
  }
  else
  {
    DestroyWindow( m_hVerticalSeparatorL );
    m_hVerticalSeparatorL = CreateWindowEx(
      0,
      L"STATIC",
      NULL,
      WS_CHILD | WS_VISIBLE | ( m_separatorBrush ? 0 : SS_ETCHEDHORZ ),
      real_category_button_margin(), m_vertical_separator_y - 1, m_vertical_separator_width, 2,
      m_hwnd,
      NULL,
      m_hInstance,
      NULL
    );
  }

  if( !m_hVerticalSeparatorR )
  {
    m_hVerticalSeparatorR = CreateWindowEx(
      0,
      L"STATIC",
      NULL,
      WS_CHILD | WS_VISIBLE | ( m_separatorBrush ? 0 : SS_ETCHEDHORZ ),
      real_category_button_margin() * 3 + m_vertical_separator_width + m_display_text_size.cx, m_vertical_separator_y - 1, m_vertical_separator_width, 2,
      m_hwnd,
      NULL,
      m_hInstance,
      NULL
    );
  }
  else
  {
    DestroyWindow( m_hVerticalSeparatorR );
    m_hVerticalSeparatorR = CreateWindowEx(
      0,
      L"STATIC",
      NULL,
      WS_CHILD | WS_VISIBLE | ( m_separatorBrush ? 0 : SS_ETCHEDHORZ ),
      real_category_button_margin() * 3 + m_vertical_separator_width + m_display_text_size.cx, m_vertical_separator_y - 1, m_vertical_separator_width, 2,
      m_hwnd,
      NULL,
      m_hInstance,
      NULL
    );
  }
}

void CategoryWindow::UpdatePhraseButtonIcons()
{
  RedrawWindow( m_hwnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW );
  if( m_selectedCategoryIndex < 0 || m_selectedCategoryIndex >= (int) m_categories.size() ) return;

  // Bound the iteration by both vectors — sizes can diverge briefly during
  // edit/move operations and indexing past the smaller would be OOB.
  const auto & phrases = m_categories[m_selectedCategoryIndex].phrases;
  const size_t count = min( m_phraseButtons.size(), phrases.size() );
  for( size_t i = 0; i < count; ++i )
    SetSSButtonIcon( m_phraseButtons[i], phrases[i].icon, m_phraseButtonConfig, m_icoFileFolders, false );
}

void CategoryWindow::UpdateButtonIcons()
{
  UpdatePhraseButtonIcons(); // already invalidates and refreshes phrase icons
  const size_t count = min( m_categoryButtons.size(), m_categories.size() );
  for( size_t i = 0; i < count; ++i )
    SetSSButtonIcon( m_categoryButtons[i], m_categories[i].icon, m_categoryButtonConfig, m_icoFileFolders, false );
}

void CategoryWindow::CreatePhraseButtons( const Category & category )
{
  m_phraseButtons.clear();

  if( !m_hPhraseButtonFont )
    m_hPhraseButtonFont = CreateStyledFont( PhrasePropsForCategory( m_selectedCategoryIndex ), false );

  int row = 0;
  int col = 0;
  int x = 0;
  int y = 0;
  for( size_t i = 0; i < category.phrases.size(); i++ )
  {
    row = i / m_phrases_per_row;
    col = i % m_phrases_per_row;

    if( m_rtlLayout )
    {
      col = ( m_phrases_per_row - 1 ) - col;
    }

    x = real_phrase_button_margin() + col * ( real_phrase_button_width() + real_phrase_button_margin() + m_free_inner_phrase_buttons_margin );
    y = m_phrase_buttons_start_y + row * ( real_phrase_button_height() + real_phrase_button_margin() );

    m_phraseButtons.emplace_back( SSButton() );
    if( !m_phraseButtons.back().Create( m_hwnd, m_hInstance, 2000 + i,
      PhraseToButtonText( category.phrases[i] ).c_str(),
      x, y, real_phrase_button_width(), real_phrase_button_height(),
      m_phraseButtonStyle,
      m_rtlLayout ? ( WS_EX_LAYOUTRTL | WS_EX_RTLREADING ) : 0,
      m_phraseButtonConfig ) )
    {
      // The entry stays in the vector so indices keep matching phrases, but a
      // phrase with no button is invisible and unselectable — the failure that
      // made a pasted 90k-character phrase look unsaved. Never silent again.
      OutputDebugStringW( ( L"[CategoryWindow] phrase button " + std::to_wstring( i ) + L" could not be created\n" ).c_str() );
    }
    m_phraseButtons.back().SetFont( m_hPhraseButtonFont );
    // move icon setting afterward to avoid painting delay when creating buttons
    //SetSSButtonIcon( m_phraseButtons.back(), category.phrases[i].icon, m_buttonConfig, m_icoFileFolders, false );
  }
}

void CategoryWindow::OnCategorySelected( int categoryIndex )
{
  if( categoryIndex >= 0 && categoryIndex < (int) m_categories.size() )
  {
    if( m_selectedCategoryIndex >= 0 && m_selectedCategoryIndex < (int) m_categoryButtons.size() )
    {
      SSButton & prev = m_categoryButtons[m_selectedCategoryIndex];
      prev.SetFont( m_hCategoryButtonFont );
      prev.SetStyle( m_categoryButtonStyle );
    }

    m_selectedCategoryIndex = categoryIndex;
    m_categorySelectedLast = true;
    m_selectedPhraseIndex = -1;
    UpdatePhraseMetricsForCategory( categoryIndex ); // per-category phrase style/metrics (STY-F43)
    LayoutCalcs();
    CreatePhraseButtons( m_categories[categoryIndex] );
    SSButton & sel = m_categoryButtons[m_selectedCategoryIndex];
    sel.SetFont( m_hSelectedCategoryButtonFont );
    sel.SetStyle( m_categoryButtonStyle | BS_FLAT ); // selected marker: bold + flat (STY-F44)
    sel.SetFocus();
  }
}

bool CategoryWindow::SaveCategories()
{
  const bool saved = RegistryManager::SaveCategoriesToRegistry( m_categories, m_language, true, m_boardStyleRaw );

  if( saved )
  {
    m_saveFailureReported = false; // re-arm: a later failure warns again
    return true;
  }

  // Warn once per run of consecutive failures. A modal on every edit would be
  // worse than useless for someone driving the board by gaze, but staying
  // silent loses the user's words without telling them (CAT-N08).
  if( !m_saveFailureReported )
  {
    m_saveFailureReported = true;
    ShowLocalizedMessageBox( m_hwnd,
      GetLocalizedString( ERROR_SAVE_FAILED_MESSAGE_ID, m_language ),
      GetLocalizedString( ERROR_TITLE_ID, m_language ),
      MB_OK | MB_ICONWARNING, m_language );
  }
  return false;
}

bool CategoryWindow::ShowEditDialog( std::wstring & text, bool isCategory, bool add )
{
  // The caller says what is edited: the index-based calls can act on a button
  // that is not the last selection, so m_categorySelectedLast may not match.
  EditDialogContext ctx{ &text, m_language, isCategory, add };

  INT_PTR res = DialogBoxParam( m_hInstance, MAKEINTRESOURCE( IDD_EDIT_DIALOG ), m_hwnd, CategoryWindow::EditDialogProc, (LPARAM) &ctx );
  return ( res == IDOK );
}

INT_PTR CALLBACK CategoryWindow::EditDialogProc( HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam )
{
  switch( message )
  {
    case WM_INITDIALOG:
    {
      auto * ctx = reinterpret_cast<EditDialogContext *>( lParam );
      if( !ctx || !ctx->text ) return FALSE;
      SetWindowLongPtr( hDlg, GWLP_USERDATA, (LONG_PTR) ctx );
      SSButton::ConvertDialogPushButtons( hDlg ); // dwell-able OK / Cancel (BTN-F75)
      // Lift the control's 30,000-character default so a paste is not cut
      // before we ever read it (CAT-N06).
      SendDlgItemMessage( hDlg, IDC_EDIT_DIALOG_TEXT, EM_SETLIMITTEXT, 0, 0 );
      SetDlgItemText( hDlg, IDC_EDIT_DIALOG_TEXT, ctx->text->c_str() );
      if( ctx->add )
      {
        SetWindowText( hDlg, GetLocalizedString( ( ctx->isCategory ? ADD_DIALOG_CATEGORY_TITLE_ID : ADD_DIALOG_PHRASE_TITLE_ID ), ctx->language ) );
        SetDlgItemText( hDlg, IDC_EDIT_DIALOG_LABEL_TEXT, GetLocalizedString( ( ctx->isCategory ? ADD_DIALOG_CATEGORY_TEXT_LABEL_ID : ADD_DIALOG_PHRASE_TEXT_LABEL_ID ), ctx->language ) );
        SetDlgItemText( hDlg, IDOK, GetLocalizedString( ADD_DIALOG_OK_BUTTON_ID, ctx->language ) );
        SetDlgItemText( hDlg, IDCANCEL, GetLocalizedString( ADD_DIALOG_CANCEL_BUTTON_ID, ctx->language ) );
      }
      else
      {
        SetWindowText( hDlg, GetLocalizedString( ( ctx->isCategory ? EDIT_DIALOG_CATEGORY_TITLE_ID : EDIT_DIALOG_PHRASE_TITLE_ID ), ctx->language ) );

        std::wstring labelText = std::wstring( GetLocalizedString( EDIT_DIALOG_TEXT_LABEL_ID, ctx->language ) ) + L"'" + *( ctx->text ) + L"'";
        SetDlgItemText( hDlg, IDC_EDIT_DIALOG_LABEL_TEXT, labelText.c_str() );
        SetDlgItemText( hDlg, IDOK, GetLocalizedString( EDIT_DIALOG_OK_BUTTON_ID, ctx->language ) );
        SetDlgItemText( hDlg, IDCANCEL, GetLocalizedString( EDIT_DIALOG_CANCEL_BUTTON_ID, ctx->language ) );
      }


      return TRUE;
    }
    case WM_COMMAND:
    {
      WORD id = LOWORD( wParam );
      if( id == IDOK )
      {
        auto * ctx = reinterpret_cast<EditDialogContext *>( GetWindowLongPtr( hDlg, GWLP_USERDATA ) );
        if( ctx && ctx->text )
        {
          // Sized from the control (a pasted paragraph used to be cut at 1024
          // wchar) and normalized here, the single choke point every category
          // and phrase edit/add passes through (CAT-F50). Normalizing on the
          // way in means the user sees the joined text in the list before it
          // is saved, instead of it being rewritten silently later.
          *( ctx->text ) = NormalizePhraseText( ReadEditControlText( GetDlgItem( hDlg, IDC_EDIT_DIALOG_TEXT ) ) );
        }
        EndDialog( hDlg, IDOK );
        return TRUE;
      }
      else if( id == IDCANCEL )
      {
        EndDialog( hDlg, IDCANCEL );
        return TRUE;
      }
      break;
    }
  }
  return FALSE;
}


// ---------------------------------------------------------------------------
// Bulk entry from text (categories-phrases.spec.md CAT-F52..F56, CAT-N09)
// ---------------------------------------------------------------------------

// Longest phrase text shown in a preview row; the phrase itself is never cut.
#define TEXT_PREVIEW_MAX_ROW_LENGTH 300

struct TextPreviewContext
{
  const std::wstring * message;
  const std::vector<Phrase> * phrases;
  std::wstring language;
};

// Each paragraph goes through the same marker grammar as the F7 dialog, so
// "<icon>##<text>::<audio>" becomes an icon + audio phrase (CAT-F52).
// Paragraphs that leave neither text nor audio (a bare "<icon>##") are dropped.
static std::vector<Phrase> ParagraphsToPhrases( const std::wstring & text )
{
  std::vector<Phrase> phrases;
  for( const std::wstring & paragraph : SplitTextIntoParagraphs( text ) )
  {
    Phrase phrase = DeserializePhrase( paragraph );
    if( !phrase.text.empty() || !phrase.audioFile.empty() )
      phrases.push_back( phrase );
  }
  return phrases;
}

bool CategoryWindow::ShowTextPreviewDialog( const std::wstring & message, const std::vector<Phrase> & phrases )
{
  TextPreviewContext ctx{ &message, &phrases, m_language };

  // A drop arrives while Explorer is in front; bring the board forward so the
  // preview does not open behind it.
  SetForegroundWindow( m_hwnd );
  bool previousValue = m_minimizeWhenLosingFocus;
  m_minimizeWhenLosingFocus = false;
  INT_PTR res = DialogBoxParam( m_hInstance, MAKEINTRESOURCE( IDD_TEXT_PREVIEW_DIALOG ), m_hwnd, CategoryWindow::TextPreviewDialogProc, (LPARAM) &ctx );
  m_minimizeWhenLosingFocus = previousValue;
  return ( res == IDOK );
}

INT_PTR CALLBACK CategoryWindow::TextPreviewDialogProc( HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam )
{
  switch( message )
  {
    case WM_INITDIALOG:
    {
      auto * ctx = reinterpret_cast<TextPreviewContext *>( lParam );
      if( !ctx || !ctx->message || !ctx->phrases ) return FALSE;
      SSButton::ConvertDialogPushButtons( hDlg ); // dwell-able OK / Cancel (BTN-F75)

      std::wstring title = std::wstring( GetLocalizedString( TEXT_PREVIEW_TITLE_ID, ctx->language ) ) + L" (" + std::to_wstring( ctx->phrases->size() ) + L")";
      SetWindowText( hDlg, title.c_str() );
      SetDlgItemText( hDlg, IDC_TEXT_PREVIEW_LABEL, ctx->message->c_str() );
      SetDlgItemText( hDlg, IDOK, GetLocalizedString( ADD_DIALOG_OK_BUTTON_ID, ctx->language ) );
      SetDlgItemText( hDlg, IDCANCEL, GetLocalizedString( ADD_DIALOG_CANCEL_BUTTON_ID, ctx->language ) );

      HWND hList = GetDlgItem( hDlg, IDC_TEXT_PREVIEW_LIST );
      SendMessage( hList, LB_INITSTORAGE, ctx->phrases->size(), ctx->phrases->size() * 64 * sizeof( wchar_t ) );
      HDC hdc = GetDC( hList );
      HFONT oldFont = (HFONT) SelectObject( hdc, (HFONT) SendMessage( hList, WM_GETFONT, 0, 0 ) );
      int widest = 0;
      for( size_t i = 0; i < ctx->phrases->size(); i++ )
      {
        const Phrase & phrase = ( *ctx->phrases )[i];
        std::wstring row = std::to_wstring( i + 1 ) + L". ";
        if( !phrase.icon.empty() ) row += phrase.icon + L" ";
        std::wstring shown = PhraseToButtonText( phrase );
        if( shown.size() > TEXT_PREVIEW_MAX_ROW_LENGTH )
          shown = shown.substr( 0, TEXT_PREVIEW_MAX_ROW_LENGTH ) + L"…";
        row += shown;
        if( !phrase.audioFile.empty() ) row += L"  (" + phrase.audioFile + L")";
        SendMessage( hList, LB_ADDSTRING, 0, (LPARAM) row.c_str() );
        SIZE size;
        if( GetTextExtentPoint32( hdc, row.c_str(), (int) row.size(), &size ) && size.cx > widest )
          widest = size.cx;
      }
      SelectObject( hdc, oldFont );
      ReleaseDC( hList, hdc );
      SendMessage( hList, LB_SETHORIZONTALEXTENT, widest + 8, 0 );
      return TRUE;
    }
    case WM_COMMAND:
    {
      WORD id = LOWORD( wParam );
      if( id == IDOK || id == IDCANCEL )
      {
        EndDialog( hDlg, id );
        return TRUE;
      }
      break;
    }
  }
  return FALSE;
}

void CategoryWindow::PasteClipboardAsPhrases()
{
  if( m_selectedCategoryIndex < 0 || m_selectedCategoryIndex >= (int) m_categories.size() ) return;
  if( !IsClipboardFormatAvailable( CF_UNICODETEXT ) ) return;
  if( !OpenClipboard( m_hwnd ) ) return;

  std::wstring pasted;
  if( HANDLE hData = GetClipboardData( CF_UNICODETEXT ) )
  {
    if( const wchar_t * src = (const wchar_t *) GlobalLock( hData ) )
    {
      pasted = src;
      GlobalUnlock( hData );
    }
  }
  CloseClipboard();

  std::vector<Phrase> phrases = ParagraphsToPhrases( pasted );
  if( phrases.empty() )
  {
    ShowLocalizedMessageBox( m_hwnd, GetLocalizedString( TEXT_PREVIEW_NO_TEXT_MESSAGE_ID, m_language ), GetLocalizedString( TEXT_PREVIEW_TITLE_ID, m_language ), MB_OK | MB_ICONINFORMATION, m_language );
    return;
  }

  std::wstring message = std::wstring( GetLocalizedString( TEXT_PREVIEW_ADD_MESSAGE1_ID, m_language ) ) + m_categories[m_selectedCategoryIndex].name + GetLocalizedString( TEXT_PREVIEW_ADD_MESSAGE2_ID, m_language );
  if( !ShowTextPreviewDialog( message, phrases ) ) return;

  // After the selected phrase, or at the end when only a category is selected
  // (CAT-F53). The last inserted phrase becomes the selection without being
  // loaded into the input box, so a bulk paste never speaks on its own.
  Category & category = m_categories[m_selectedCategoryIndex];
  size_t insertPos = ( m_selectedPhraseIndex >= 0 && m_selectedPhraseIndex < (int) category.phrases.size() ) ? (size_t) m_selectedPhraseIndex + 1 : category.phrases.size();
  category.phrases.insert( category.phrases.begin() + insertPos, phrases.begin(), phrases.end() );
  m_selectedPhraseIndex = (int) ( insertPos + phrases.size() - 1 );
  m_categorySelectedLast = false;

  CreatePhraseButtons( category );
  UpdatePhraseButtonIcons();
  if( m_selectedPhraseIndex < (int) m_phraseButtons.size() )
    m_phraseButtons[m_selectedPhraseIndex].SetFocus();
  SaveCategories(); // once for the whole paste (CAT-N09)
}

void CategoryWindow::AddCategoriesFromDroppedFiles( HDROP hDrop )
{
  UINT count = DragQueryFile( hDrop, 0xFFFFFFFF, nullptr, 0 );
  std::vector<std::wstring> files;
  for( UINT i = 0; i < count; i++ )
  {
    UINT len = DragQueryFile( hDrop, i, nullptr, 0 );
    if( !len ) continue;
    std::wstring path( (size_t) len + 1, L'\0' );
    DragQueryFile( hDrop, i, &path[0], len + 1 );
    path.resize( len );
    files.push_back( path );
  }
  // In drop order, each by type (CAT-F54): .txt → a new category after its own
  // preview; .wav/.mp3 → sound phrases, all of the drop's sounds together in
  // one preview where the first one appears (CAT-F57); a board (.ssc/.ssz, or
  // anything that sniffs as a Zip, as F9 decides) → ProcessSSFile, which asks
  // first (PORT-F15). Anything else is ignored.
  auto isSound = []( const std::wstring & p ) { return StringEndsWithCI( p, L".wav" ) || StringEndsWithCI( p, L".mp3" ); };
  bool soundsHandled = false;
  for( const std::wstring & path : files )
  {
    if( StringEndsWithCI( path, L".txt" ) )
    {
      AddCategoryFromTextFile( path );
    }
    else if( isSound( path ) )
    {
      if( soundsHandled ) continue;
      soundsHandled = true;
      std::vector<std::wstring> sounds;
      for( const std::wstring & p : files )
        if( isSound( p ) ) sounds.push_back( p );
      AddSoundPhrasesFromFiles( sounds );
    }
    else if( StringEndsWithCI( path, L".ssc" ) || StringEndsWithCI( path, L".ssz" ) || IsZipArchive( path ) )
    {
      ProcessSSFile( path );
    }
  }
}

void CategoryWindow::AddSoundPhrasesFromFiles( const std::vector<std::wstring> & filePaths )
{
  if( filePaths.empty() ) return;
  if( m_selectedCategoryIndex < 0 || m_selectedCategoryIndex >= (int) m_categories.size() ) return; // CAT-F57: needs a category

  // One phrase per file: the label is the file name without its extension
  // (CAT-F50), the audio is the file. Shown with the original names; the
  // installed name may differ after the copy (CAT-F58).
  std::vector<Phrase> phrases;
  for( const std::wstring & path : filePaths )
  {
    size_t nameStart = path.find_last_of( L"\\/" );
    std::wstring name = ( nameStart == std::wstring::npos ) ? path : path.substr( nameStart + 1 );
    size_t dot = name.find_last_of( L'.' );
    Phrase phrase;
    phrase.text = NormalizePhraseText( ( dot == std::wstring::npos ) ? name : name.substr( 0, dot ) );
    phrase.audioFile = name;
    phrases.push_back( phrase );
  }

  std::wstring message = std::wstring( GetLocalizedString( TEXT_PREVIEW_ADD_MESSAGE1_ID, m_language ) ) + m_categories[m_selectedCategoryIndex].name + GetLocalizedString( TEXT_PREVIEW_ADD_MESSAGE2_ID, m_language );
  if( !ShowTextPreviewDialog( message, phrases ) ) return; // Cancel: nothing copied, nothing added

  // Into the board's own resource folder when its style defines one, else the
  // shared default resource folder — the same target as a .ssz import
  // (PORT-F33), and the first folders the sound lookup searches (SND-F10).
  const std::wstring targetFolder = m_boardResourceFolder.empty() ? GetDefaultResourceFolder() : m_boardResourceFolder;
  CreateDirectoryW( GetDefaultResourceFolder().c_str(), nullptr );

  std::vector<Phrase> added;
  for( size_t i = 0; i < phrases.size(); i++ )
  {
    const std::wstring installed = CopyFileIntoFolder( filePaths[i], targetFolder );
    if( installed.empty() )
    {
      bool previousValue = m_minimizeWhenLosingFocus;
      m_minimizeWhenLosingFocus = false;
      std::wstring text = std::wstring( GetLocalizedString( SOUND_DROP_COPY_FAILED_MESSAGE1_ID, m_language ) ) + phrases[i].audioFile + GetLocalizedString( SOUND_DROP_COPY_FAILED_MESSAGE2_ID, m_language );
      ShowLocalizedMessageBox( m_hwnd, text.c_str(), GetLocalizedString( ERROR_TITLE_ID, m_language ), MB_OK | MB_ICONWARNING, m_language );
      m_minimizeWhenLosingFocus = previousValue;
      continue;
    }
    phrases[i].audioFile = installed;
    added.push_back( phrases[i] );
  }
  if( added.empty() ) return;

  // After the selected phrase, or at the end (CAT-F53); the last one becomes
  // the selection without being loaded or played.
  Category & category = m_categories[m_selectedCategoryIndex];
  size_t insertPos = ( m_selectedPhraseIndex >= 0 && m_selectedPhraseIndex < (int) category.phrases.size() ) ? (size_t) m_selectedPhraseIndex + 1 : category.phrases.size();
  category.phrases.insert( category.phrases.begin() + insertPos, added.begin(), added.end() );
  m_selectedPhraseIndex = (int) ( insertPos + added.size() - 1 );
  m_categorySelectedLast = false;

  CreatePhraseButtons( category );
  UpdatePhraseButtonIcons();
  if( m_selectedPhraseIndex < (int) m_phraseButtons.size() )
    m_phraseButtons[m_selectedPhraseIndex].SetFocus();
  SaveCategories(); // once for the whole drop (CAT-N09)
}

void CategoryWindow::ProcessSSFile( const std::wstring & filePath )
{
  // A board file that arrives from outside the app — dropped on the window, or
  // opened from Explorer / the command line — is confirmed before it is
  // imported (PORT-F13/F15): a drop can happen by accident, and an import can
  // replace the whole board. No is the default button. F9 and the boards
  // button go through a file dialog and call ImportCategories directly.
  // The window is brought forward so the question does not open behind
  // Explorer.
  size_t nameStart = filePath.find_last_of( L"\\/" );
  std::wstring fileName = ( nameStart == std::wstring::npos ) ? filePath : filePath.substr( nameStart + 1 );
  std::wstring prompt = std::wstring( GetLocalizedString( IMPORT_FILE_CONFIRM_MESSAGE1_ID, m_language ) ) + fileName + GetLocalizedString( IMPORT_FILE_CONFIRM_MESSAGE2_ID, m_language );
  SetForegroundWindow( m_hwnd );
  bool previousValue = m_minimizeWhenLosingFocus;
  m_minimizeWhenLosingFocus = false;
  int answer = ShowLocalizedMessageBox( m_hwnd, prompt.c_str(), GetLocalizedString( IMPORT_FILE_CONFIRM_TITLE_ID, m_language ), MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2, m_language );
  m_minimizeWhenLosingFocus = previousValue;
  if( answer == IDYES )
    ImportCategories( filePath );
}

bool CategoryWindow::AddCategoryFromTextFile( const std::wstring & filePath )
{
  size_t nameStart = filePath.find_last_of( L"\\/" );
  nameStart = ( nameStart == std::wstring::npos ) ? 0 : nameStart + 1;
  size_t dot = filePath.find_last_of( L'.' );
  std::wstring stem = filePath.substr( nameStart, ( dot != std::wstring::npos && dot > nameStart ) ? dot - nameStart : std::wstring::npos );

  // The file name is read like a typed category name (CAT-F50 / CAT-F30).
  Category newCat = DeserializeCategory( NormalizePhraseText( stem ) );

  bool validName = !newCat.name.empty() &&
    newCat.name.compare( 0, STYLE_TOKEN_PREFIX_LENGTH, STYLE_TOKEN_PREFIX ) != 0; // STY-F23
  for( size_t i = 0; validName && i < m_categories.size(); i++ )
  {
    if( m_categories[i].name == newCat.name ) validName = false;
  }
  if( !validName )
  {
    ShowLocalizedMessageBox( m_hwnd, GetLocalizedString( CATEGORY_NAME_CONFLICT_MESSAGE_ID, m_language ), GetLocalizedString( CATEGORY_NAME_CONFLICT_TITLE_ID, m_language ), MB_OK | MB_ICONERROR, m_language );
    return false;
  }

  std::wstring text;
  std::vector<Phrase> phrases;
  if( ReadTextFile( filePath, text ) )
    phrases = ParagraphsToPhrases( text );
  if( phrases.empty() )
  {
    ShowLocalizedMessageBox( m_hwnd, GetLocalizedString( TEXT_PREVIEW_NO_TEXT_MESSAGE_ID, m_language ), GetLocalizedString( TEXT_PREVIEW_TITLE_ID, m_language ), MB_OK | MB_ICONINFORMATION, m_language );
    return false;
  }

  std::wstring message = std::wstring( GetLocalizedString( TEXT_PREVIEW_NEW_CATEGORY_MESSAGE1_ID, m_language ) ) + newCat.name + GetLocalizedString( TEXT_PREVIEW_NEW_CATEGORY_MESSAGE2_ID, m_language );
  if( !ShowTextPreviewDialog( message, phrases ) ) return false;

  // Inserted after the selected category, as F7 does (CAT-F10), then selected.
  newCat.phrases = phrases;
  size_t insertPos = ( m_selectedCategoryIndex >= 0 && m_selectedCategoryIndex < (int) m_categories.size() ) ? (size_t) m_selectedCategoryIndex + 1 : m_categories.size();
  m_categories.insert( m_categories.begin() + insertPos, newCat );

  CreateCategoryButtons();
  m_selectedCategoryIndex = (int) insertPos;
  m_selectedPhraseIndex = -1;
  m_categorySelectedLast = true;
  OnCategorySelected( m_selectedCategoryIndex );
  UpdateButtonIcons();
  UpdatePhraseButtonIcons();
  SaveCategories(); // once per accepted file (CAT-N09)
  return true;
}

void CategoryWindow::EditBoardStyle()
{
  if( !m_mainWindow ) return;
  std::wstring editable = ReplaceAll( m_boardStyleRaw, L";", L";\r\n" );
  if( ShowEditDialog( editable, m_categorySelectedLast ) ) // title as before
  {
    std::wstring oldStyle = m_boardStyleRaw;
    m_boardStyleRaw = ReplaceAll( editable, L";\r\n", L";" );
    ApplyBoardStyle();
    CreateCategoryButtons();
    OnCategorySelected( m_selectedCategoryIndex );
    UpdateButtonIcons();
    RedrawWindow( m_hwnd, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW );

    if( ShowLocalizedMessageBox( m_hwnd, GetLocalizedString( BOARD_STYLE_CHANGED_MESSAGE_ID, m_language ), GetLocalizedString( BOARD_STYLE_CHANGED_TITLE_ID, m_language ), MB_OKCANCEL | MB_ICONINFORMATION, m_language ) == IDOK )
    {
      m_boardStyleRaw = oldStyle;
      ApplyBoardStyle();
      CreateCategoryButtons();
      OnCategorySelected( m_selectedCategoryIndex );
      UpdateButtonIcons();
      RedrawWindow( m_hwnd, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW );
    }
    else
    {
      // Style kept: a changed title moves the board resource subfolder with it
      // (merge without overwrite), then icons re-resolve from the new location.
      const std::wstring oldFolder = GetBoardResourceFolder( oldStyle );
      const std::wstring newFolder = GetBoardResourceFolder( m_boardStyleRaw );
      if( !oldFolder.empty() && !newFolder.empty()
        && _wcsicmp( oldFolder.c_str(), newFolder.c_str() ) != 0 )
      {
        MergeMoveFolder( oldFolder, newFolder );
        UpdateButtonIcons();
      }
      SaveCategories();
    }

  }
}

void CategoryWindow::EditCategory( int categoryIndex )
{
  if( categoryIndex < 0 || categoryIndex >= (int) m_categories.size() ) return;

  std::wstring editable = SerializeCategoryWithStyle( m_categories[categoryIndex] );
  if( ShowEditDialog( editable, true ) )
  {
    Category tempCategory = DeserializeCategory( editable );
    // check if the category name was changed and does not conflict with existing category names
    bool validChange = ( ( tempCategory.name != m_categories[categoryIndex].name ) || ( tempCategory.icon != m_categories[categoryIndex].icon ) || ( tempCategory.style != m_categories[categoryIndex].style ) );
    // reserved "$$" names are not allowed as category names (board-style.spec.md STY-F23)
    if( tempCategory.name.compare( 0, STYLE_TOKEN_PREFIX_LENGTH, STYLE_TOKEN_PREFIX ) == 0 )
    {
      ShowLocalizedMessageBox( m_hwnd, GetLocalizedString( CATEGORY_NAME_CONFLICT_MESSAGE_ID, m_language ), GetLocalizedString( CATEGORY_NAME_CONFLICT_TITLE_ID, m_language ), MB_OK | MB_ICONERROR, m_language );
      validChange = false;
    }
    for( size_t i = 0; i < m_categories.size(); i++ )
    {
      if( i != (size_t) categoryIndex && m_categories[i].name == tempCategory.name )
      {
        ShowLocalizedMessageBox( m_hwnd, GetLocalizedString( CATEGORY_NAME_CONFLICT_MESSAGE_ID, m_language ), GetLocalizedString( CATEGORY_NAME_CONFLICT_TITLE_ID, m_language ), MB_OK | MB_ICONERROR, m_language );
        validChange = false;
      }
    }

    if( validChange )
    {
      m_categories[categoryIndex].name = tempCategory.name;
      m_categories[categoryIndex].icon = tempCategory.icon;
      m_categories[categoryIndex].style = tempCategory.style;
      if( categoryIndex < (int) m_categoryButtons.size() )
      {
        m_categoryButtons[categoryIndex].SetText( tempCategory.name );
        m_categoryButtons[categoryIndex].SetConfig( CategoryButtonConfigFor( categoryIndex ) );
        SetSSButtonIcon( m_categoryButtons[categoryIndex], tempCategory.icon, m_categoryButtonConfig, m_icoFileFolders, m_zoom_factor );
      }
      if( categoryIndex == m_selectedCategoryIndex )
      {
        // Re-select so the phrase buttons pick up a possibly-changed category style.
        OnCategorySelected( categoryIndex );
        UpdatePhraseButtonIcons();
      }
      SaveCategories();
    }
  }
}

void CategoryWindow::EditPhrase( int categoryIndex, int phraseIndex )
{
  if( categoryIndex < 0 || categoryIndex >= (int) m_categories.size() ) return;
  if( phraseIndex < 0 || phraseIndex >= (int) m_categories[categoryIndex].phrases.size() ) return;

  auto & phrase = m_categories[categoryIndex].phrases[phraseIndex];
  std::wstring editable = SerializePhrase( phrase );
  if( ShowEditDialog( editable, false ) )
  {
    phrase = DeserializePhrase( editable );

    SaveCategories();

    if( categoryIndex == m_selectedCategoryIndex )
    {
      if( phraseIndex < (int) m_phraseButtons.size() )
      {
        m_phraseButtons[phraseIndex].SetText( PhraseToButtonText( phrase ) );
        SetSSButtonIcon( m_phraseButtons[phraseIndex], phrase.icon, m_phraseButtonConfig, m_icoFileFolders, m_zoom_factor );
      }
      // Only the selected phrase's own edit refreshes the main window's text:
      // editing another phrase must not replace what the user typed (CAT-F62).
      if( phraseIndex == m_selectedPhraseIndex )
        OnPhraseSelected( m_selectedPhraseIndex );
    }
  }
}

void CategoryWindow::EditLastSelection()
{
  if( !m_mainWindow ) return;

  if( m_selectedCategoryIndex < 0 || m_selectedCategoryIndex >= (int) m_categories.size() )
    return;

  bool previousValue = m_minimizeWhenLosingFocus;
  m_minimizeWhenLosingFocus = false; // Prevent the window from hiding when the edit dialog is opened

  if( m_categorySelectedLast )
  {
    EditCategory( m_selectedCategoryIndex );
  }
  else
  {
    if( m_selectedCategoryIndex >= 0 && m_selectedCategoryIndex < (int) m_categories.size() )
    {
      if( m_selectedPhraseIndex >= 0 && m_selectedPhraseIndex < (int) m_categories[m_selectedCategoryIndex].phrases.size() )
      {
        EditPhrase( m_selectedCategoryIndex, m_selectedPhraseIndex );
      }
    }
  }

  m_minimizeWhenLosingFocus = previousValue;
}

void CategoryWindow::AddAfterCategory( int categoryIndex )
{
  if( categoryIndex < -1 || categoryIndex >= (int) m_categories.size() ) return;

  std::wstring editable;
  if( ShowEditDialog( editable, true, true ) && !editable.empty() )
  {
    Category newCat = DeserializeCategory( editable );

    // check if the category name does not conflict with existing category names
    bool validChange = true;
    // reserved "$$" names are not allowed as category names (board-style.spec.md STY-F23)
    if( newCat.name.compare( 0, STYLE_TOKEN_PREFIX_LENGTH, STYLE_TOKEN_PREFIX ) == 0 )
    {
      ShowLocalizedMessageBox( m_hwnd, GetLocalizedString( CATEGORY_NAME_CONFLICT_MESSAGE_ID, m_language ), GetLocalizedString( CATEGORY_NAME_CONFLICT_TITLE_ID, m_language ), MB_OK | MB_ICONERROR, m_language );
      validChange = false;
    }
    for( size_t i = 0; i < m_categories.size(); i++ )
    {
      if( m_categories[i].name == newCat.name )
      {
        ShowLocalizedMessageBox( m_hwnd, GetLocalizedString( CATEGORY_NAME_CONFLICT_MESSAGE_ID, m_language ), GetLocalizedString( CATEGORY_NAME_CONFLICT_TITLE_ID, m_language ), MB_OK | MB_ICONERROR, m_language );
        validChange = false;
      }
    }

    if( validChange )
    {
      size_t insertPos = ( categoryIndex >= 0 ) ? (size_t) categoryIndex + 1 : m_categories.size();
      Phrase newPhrase;
      newPhrase.text = GetLocalizedString( NEW_PHRASE_DEFAULT_TEXT_ID, m_language );
      m_categories.insert( m_categories.begin() + insertPos, newCat );
      m_categories[insertPos].phrases.push_back( newPhrase );

      CreateCategoryButtons();
      if( m_categories_per_row > 0 && ( m_categories.size() - 1 ) % m_categories_per_row == 0 )
        RefreshLayout(); // new row added, so re-layout all buttons     

      if( categoryIndex == m_selectedCategoryIndex )
      {
        m_selectedCategoryIndex = (int) insertPos;
        m_selectedPhraseIndex = -1;
        m_categorySelectedLast = true;
        OnCategorySelected( m_selectedCategoryIndex );
      }
      else if( m_selectedCategoryIndex >= 0 )
      {
        // The selection follows its category: it shifts only when the new one
        // went before it (not when appended from the background, index -1).
        if( m_selectedCategoryIndex >= (int) insertPos )
          m_selectedCategoryIndex++;
        if( m_selectedCategoryIndex < (int) m_categoryButtons.size() )
        {
          SSButton & sel = m_categoryButtons[m_selectedCategoryIndex];
          sel.SetFont( m_hSelectedCategoryButtonFont );
          sel.SetStyle( m_categoryButtonStyle | BS_FLAT ); // selected marker: bold + flat (STY-F44)
          sel.SetFocus();
        }
      }
      UpdateButtonIcons();
      SaveCategories();
    }
  }
}

void CategoryWindow::AddAfterPhrase( int categoryIndex, int phraseIndex )
{
  if( categoryIndex < 0 || categoryIndex >= (int) m_categories.size() ) return;
  if( phraseIndex < -1 || phraseIndex >= (int) m_categories[categoryIndex].phrases.size() ) return;

  auto & category = m_categories[categoryIndex];

  std::wstring editable;
  if( ShowEditDialog( editable, false, true ) && !editable.empty() )
  {
    m_categorySelectedLast = false;

    Phrase newPhrase = DeserializePhrase( editable );

    size_t insertPos = ( phraseIndex >= 0 ) ? (size_t) phraseIndex + 1 : category.phrases.size();
    category.phrases.insert( category.phrases.begin() + insertPos, newPhrase );
    if( categoryIndex == m_selectedCategoryIndex )
    {
      m_selectedPhraseIndex = (int) insertPos;
      CreatePhraseButtons( category ); // already clears m_phraseButtons internally
      OnPhraseSelected( (int) insertPos );
      UpdatePhraseButtonIcons();
    }
    SaveCategories();
  }
}

void CategoryWindow::AddAfterSelection()
{
  bool previousValue = m_minimizeWhenLosingFocus;
  m_minimizeWhenLosingFocus = false;

  if( m_categorySelectedLast || m_selectedPhraseIndex == -1 )
  {
    // Add category after current selection (or at end if none)
    bool oldFlag = m_categorySelectedLast;
    m_categorySelectedLast = true;
    AddAfterCategory( m_selectedCategoryIndex );
    m_categorySelectedLast = oldFlag;
  }
  else
  {
    // Add phrase after current phrase in the selected category
    if( m_selectedCategoryIndex < 0 || m_selectedCategoryIndex >= (int) m_categories.size() )
    {
      m_minimizeWhenLosingFocus = previousValue;
      return;
    }
    bool oldFlag = m_categorySelectedLast;
    AddAfterPhrase( m_selectedCategoryIndex, m_selectedPhraseIndex );
    m_categorySelectedLast = oldFlag;
  }

  m_minimizeWhenLosingFocus = previousValue;
}

void CategoryWindow::MoveCategoryOnePosition( int categoryIndex, int delta )
{
  if( delta != -1 && delta != 1 ) return;
  if( categoryIndex < 0 || categoryIndex >= (int) m_categories.size() ) return;


  int newIndex = categoryIndex + delta;
  if( newIndex >= 0 && newIndex < (int) m_categories.size() )
  {
    std::swap( m_categories[categoryIndex], m_categories[newIndex] );
    if( max( categoryIndex, newIndex ) < (int) m_categoryButtons.size() )
    {
      SSButton & prev = m_categoryButtons[categoryIndex];
      if( newIndex == m_selectedCategoryIndex )
      {
        if( m_hSelectedCategoryButtonFont )
          prev.SetFont( m_hSelectedCategoryButtonFont );
        prev.SetStyle( m_categoryButtonStyle | BS_FLAT );
        prev.SetFocus();
      }
      else
      {
        if( m_hCategoryButtonFont )
          prev.SetFont( m_hCategoryButtonFont );
        prev.SetStyle( m_categoryButtonStyle, /*reframe=*/false );
      }
      prev.SetText( m_categories[categoryIndex].name );
      prev.SetConfig( CategoryButtonConfigFor( categoryIndex ) ); // swapped: per-category colors follow the data
      SetSSButtonIcon( prev, m_categories[categoryIndex].icon, m_categoryButtonConfig, m_icoFileFolders, m_zoom_factor );

      SSButton & sel = m_categoryButtons[newIndex];
      if( categoryIndex == m_selectedCategoryIndex )
      {
        m_selectedCategoryIndex = newIndex;
        if( m_hSelectedCategoryButtonFont )
          sel.SetFont( m_hSelectedCategoryButtonFont );
        sel.SetStyle( m_categoryButtonStyle | BS_FLAT );
        sel.SetFocus();
      }
      else
      {
        if( newIndex == m_selectedCategoryIndex )
          m_selectedCategoryIndex = categoryIndex;
        if( m_hCategoryButtonFont )
          sel.SetFont( m_hCategoryButtonFont );
        sel.SetStyle( m_categoryButtonStyle, /*reframe=*/false );
      }
      sel.SetText( m_categories[newIndex].name );
      sel.SetConfig( CategoryButtonConfigFor( newIndex ) );
      SetSSButtonIcon( sel, m_categories[newIndex].icon, m_categoryButtonConfig, m_icoFileFolders, m_zoom_factor );
    }
    else
    {
      if( categoryIndex == m_selectedCategoryIndex )
      {
        m_selectedCategoryIndex = newIndex;
        CreateCategoryButtons();
        OnCategorySelected( m_selectedCategoryIndex );
        UpdateButtonIcons();
      }
    }
    SaveCategories();
  }
}

void CategoryWindow::MovePhraseOnePosition( int categoryIndex, int phraseIndex, int delta )
{
  if( delta != -1 && delta != 1 ) return;
  if( categoryIndex < 0 || categoryIndex >= (int) m_categories.size() ) return;
  if( phraseIndex < 0 || phraseIndex >= (int) m_categories[categoryIndex].phrases.size() ) return;

  auto & category = m_categories[categoryIndex];
  int newIndex = phraseIndex + delta;
  if( newIndex >= 0 && newIndex < (int) category.phrases.size() )
  {
    std::swap( category.phrases[phraseIndex], category.phrases[newIndex] );
    if( categoryIndex == m_selectedCategoryIndex )
    {
      if( max( phraseIndex, newIndex ) < (int) m_phraseButtons.size() )
      {
        const auto & curPhrase = category.phrases[phraseIndex];
        const auto & newPhrase = category.phrases[newIndex];
        m_phraseButtons[phraseIndex].SetText( PhraseToButtonText( curPhrase ) );
        SetSSButtonIcon( m_phraseButtons[phraseIndex], curPhrase.icon, m_phraseButtonConfig, m_icoFileFolders, m_zoom_factor );
        m_phraseButtons[newIndex].SetText( PhraseToButtonText( newPhrase ) );
        SetSSButtonIcon( m_phraseButtons[newIndex], newPhrase.icon, m_phraseButtonConfig, m_icoFileFolders, m_zoom_factor );
      }
      else
      {
        CreatePhraseButtons( category );
      }

      // The selection follows its phrase (CAT-F62).
      if( m_selectedPhraseIndex == phraseIndex )
        m_selectedPhraseIndex = newIndex;
      else if( m_selectedPhraseIndex == newIndex )
        m_selectedPhraseIndex = phraseIndex;
    }
    SaveCategories();
  }
}

void CategoryWindow::MoveSelection( int delta )
{
  if( delta == 0 ) return;
  if( m_selectedCategoryIndex < 0 || m_selectedCategoryIndex >= (int) m_categories.size() ) return;

  bool previousValue = m_minimizeWhenLosingFocus;
  m_minimizeWhenLosingFocus = false;

  if( m_categorySelectedLast )
  {
    MoveCategoryOnePosition( m_selectedCategoryIndex, delta );
  }
  else
  {
    MovePhraseOnePosition( m_selectedCategoryIndex, m_selectedPhraseIndex, delta );
  }

  m_minimizeWhenLosingFocus = previousValue;
}

void CategoryWindow::DeleteCategory( int categoryIndex )
{
  if( categoryIndex < 0 || categoryIndex >= (int) m_categories.size() ) return;

  const std::wstring & name = m_categories[categoryIndex].name;
  std::wstring prompt = GetLocalizedString( DELETE_CATEGORY_CONFIRMATION_MESSAGE1_ID, m_language ) + name + GetLocalizedString( DELETE_CATEGORY_CONFIRMATION_MESSAGE2_ID, m_language );
  if( ShowLocalizedMessageBox( m_hwnd, prompt.c_str(), GetLocalizedString( DELETE_CATEGORY_CONFIRMATION_TITLE_ID, m_language ), MB_YESNO | MB_ICONQUESTION, m_language ) == IDYES )
  {
    m_categories.erase( m_categories.begin() + categoryIndex );
    CreateCategoryButtons();
    m_phraseButtons.clear(); // no phrases shown until a category is re-selected below
    if( m_selectedCategoryIndex == categoryIndex )
    {
      m_selectedCategoryIndex = -1;
      m_selectedPhraseIndex = -1;
      if( !m_categories.empty() )
      {
        OnCategorySelected( 0 );
      }
    }
    else
    {
      if( m_selectedCategoryIndex > categoryIndex )
        m_selectedCategoryIndex--;
      OnCategorySelected( m_selectedCategoryIndex );
    }
    UpdateButtonIcons();
    SaveCategories();
  }
}

void CategoryWindow::DeletePhrase( int categoryIndex, int phraseIndex )
{
  if( categoryIndex < 0 || categoryIndex >= (int) m_categories.size() ) return;
  if( phraseIndex < 0 || phraseIndex >= (int) m_categories[categoryIndex].phrases.size() ) return;

  auto & category = m_categories[categoryIndex];
  if( phraseIndex >= 0 && phraseIndex < (int) category.phrases.size() )
  {
    const auto & phrase = category.phrases[phraseIndex];
    std::wstring display = PhraseToButtonText( phrase );
    std::wstring prompt = GetLocalizedString( DELETE_PHRASE_CONFIRMATION_MESSAGE1_ID, m_language ) + display + GetLocalizedString( DELETE_PHRASE_CONFIRMATION_MESSAGE2_ID, m_language );
    if( ShowLocalizedMessageBox( m_hwnd, prompt.c_str(), GetLocalizedString( DELETE_PHRASE_CONFIRMATION_TITLE_ID, m_language ), MB_YESNO | MB_ICONQUESTION, m_language ) == IDYES )
    {
      category.phrases.erase( category.phrases.begin() + phraseIndex );
      if( m_selectedCategoryIndex == categoryIndex )
      {
        if( m_selectedPhraseIndex == phraseIndex )
          m_selectedPhraseIndex = -1;
        else if( m_selectedPhraseIndex > phraseIndex )
          m_selectedPhraseIndex--;
        CreatePhraseButtons( category ); // clears internally
        UpdatePhraseButtonIcons();
      }
      SaveCategories();
    }
  }
}

void CategoryWindow::DeleteLastSelection()
{
  if( m_selectedCategoryIndex < 0 || m_selectedCategoryIndex >= (int) m_categories.size() ) return;

  bool previousValue = m_minimizeWhenLosingFocus;
  m_minimizeWhenLosingFocus = false; // keep window visible while prompting

  if( m_categorySelectedLast )
  {
    DeleteCategory( m_selectedCategoryIndex );
  }
  else
  {
    DeletePhrase( m_selectedCategoryIndex, m_selectedPhraseIndex );
  }

  m_minimizeWhenLosingFocus = previousValue;
}


void CategoryWindow::DeleteAllCategories()
{
  if( m_categories.empty() ) return;
  bool previousValue = m_minimizeWhenLosingFocus;
  m_minimizeWhenLosingFocus = false; // keep window visible while prompting
  if( ShowLocalizedMessageBox( m_hwnd, GetLocalizedString( DELETE_ALL_CATEGORIES_CONFIRMATION_MESSAGE1_ID, m_language ), GetLocalizedString( DELETE_ALL_CATEGORIES_CONFIRMATION_TITLE_ID, m_language ), MB_YESNO | MB_ICONQUESTION, m_language ) == IDYES )
  {
    if( ShowLocalizedMessageBox( m_hwnd, GetLocalizedString( DELETE_ALL_CATEGORIES_CONFIRMATION_MESSAGE2_ID, m_language ), GetLocalizedString( DELETE_ALL_CATEGORIES_CONFIRMATION_TITLE_ID, m_language ), MB_YESNO | MB_ICONQUESTION, m_language ) == IDNO )
    {
      m_categories.clear();
      m_boardStyleRaw = L"";
      ApplyBoardStyle();
      CreateCategoryButtons();
      m_phraseButtons.clear();
      m_selectedCategoryIndex = -1;
      m_selectedPhraseIndex = -1;
      UpdateButtonIcons();
      RedrawWindow( m_hwnd, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW );
      //RegistryManager::SaveCategoriesToRegistry( m_categories, m_language, true, m_boardStyleRaw );
    }
  }
  m_minimizeWhenLosingFocus = previousValue;
}

void CategoryWindow::ImportCategories( std::wstring filePath, bool quiet )
{
  if( filePath.empty() || DirectoryExists( filePath ) )
  {
    if( quiet )
    {
      OutputDebugStringW( L"[ImportCategories] No file path provided for import, and quiet mode is enabled. Import aborted.\n" );
      return;
    }

    // if no file path provided, prompt user to select file
    filePath = PromptImportCategoriesFilePath( m_hwnd, m_language, filePath );
  }

  if( !filePath.empty() ) // if user selected a file
  {
    std::vector<Category> importedCategories;
    std::wstring importedBoardStyle;
    PendingSszResources pendingResources; // stays empty on the .ssc path
    bool importedOk;

    if( IsZipArchive( filePath ) || StringEndsWithCI( filePath, L".ssz" ) )
    {
      std::wstring errorDetail;
      importedOk = ImportCategoriesFromSsz( filePath, GetAppDataCustomFolder( APP_NAME ), importedCategories, errorDetail, &importedBoardStyle, m_boardResourceFolder, &pendingResources );
      if( !importedOk && !errorDetail.empty() )
        OutputDebugStringW( ( L"[SSZ import] " + errorDetail + L"\n" ).c_str() );
    }
    else
    {
      importedOk = ImportCategoriesFromFile( filePath, importedCategories, &importedBoardStyle );
    }

    if( !importedBoardStyle.empty() )
    {
      BoardStyle imported;
      ParseBoardStyleList( importedBoardStyle, imported );
      // PORT-F14: a board made for another language is refused whole — no
      // categories, style or resources — so languages never mix on one board.
      const std::wstring fileLanguage = GetCanonicalLanguageName( imported.window.language );
      if( !imported.window.language.empty() && fileLanguage != GetCanonicalLanguageName( m_language ) )
      {
        DiscardPendingSszResources( pendingResources );
        if( quiet )
        {
          OutputDebugStringW( ( L"[ImportCategories] Board language '" + imported.window.language + L"' does not match '" + m_language + L"'. Import aborted.\n" ).c_str() );
        }
        else
        {
          if( fileLanguage.empty() )
          {
            std::wstring prompt = GetLocalizedString( IMPORT_LANGUAGE_UNSUPPORTED_MESSAGE1_ID, m_language ) + GetLanguageNativeName( imported.window.language ) + GetLocalizedString( IMPORT_LANGUAGE_UNSUPPORTED_MESSAGE2_ID, m_language );
            ShowLocalizedMessageBox( m_hwnd, prompt.c_str(), GetLocalizedString( IMPORT_LANGUAGE_UNSUPPORTED_TITLE_ID, m_language ), MB_OK | MB_ICONWARNING, m_language );
          }
          else
          {
            std::wstring prompt = GetLocalizedString( IMPORT_LANGUAGE_MISMATCH_MESSAGE1_ID, m_language ) + GetLanguageNativeName( fileLanguage )
              + ( ( fileLanguage != L"English" ) ? ( L" (" + fileLanguage + L")" ) : ( L"" ) ) + GetLocalizedString( IMPORT_LANGUAGE_MISMATCH_MESSAGE2_ID, m_language );
            ShowLocalizedMessageBox( m_hwnd, prompt.c_str(), GetLocalizedString( IMPORT_LANGUAGE_MISMATCH_TITLE_ID, m_language ), MB_OK | MB_ICONWARNING, m_language );
          }
        }
        return;
      }
    }

    if( importedOk )
    {
      // Only a style with visual properties makes the file a whole board on
      // its own; a metadata-only one (title, credits, language…) does not
      // (STY-F60, PORT-F11).
      const bool metadataOnlyStyle = !importedBoardStyle.empty() && !HasVisualBoardStyle( importedBoardStyle );
      // Restoring the automatic backup puts the previous board back exactly —
      // categories and style, whatever their shape — with no questions (PORT-F11).
      const std::wstring backupPath = GetBoardsFolder() + L"\\" + DEFAULT_BACKUP_FILE;
      const bool restoringBackup = _wcsicmp( filePath.c_str(), backupPath.c_str() ) == 0;
      const bool wholeBoard = restoringBackup || importedCategories.size() > 1 || ( !importedBoardStyle.empty() && !metadataOnlyStyle );

      // Board style (STY-F53): apply silently when none exists locally; ask
      // before replacing an existing, different one. Identical styles need
      // neither prompt nor work. A metadata-only style is never asked about:
      // a whole board replaces the style with it (so the previous look goes,
      // as everything else does), a single category leaves the style alone.
      // The decision is made first but applied only after the bundled
      // resources are safely installed, so a failed import adopts nothing.
      bool adoptIncoming = false;
      if( restoringBackup )
      {
        adoptIncoming = ( importedBoardStyle != m_boardStyleRaw ); // an unstyled backup clears the style
      }
      else if( metadataOnlyStyle )
      {
        adoptIncoming = wholeBoard && ( importedBoardStyle != m_boardStyleRaw );
      }
      else if( importedBoardStyle != m_boardStyleRaw )
      {
        adoptIncoming = quiet || m_boardStyleRaw.empty()
          || ( ShowLocalizedMessageBox( m_hwnd,
            GetLocalizedString( IMPORT_BOARD_STYLE_REPLACE_MESSAGE_ID, m_language ),
            GetLocalizedString( IMPORT_BOARD_STYLE_REPLACE_TITLE_ID, m_language ),
            MB_YESNO | MB_ICONQUESTION, m_language ) == IDYES );
      }

      // Bundled resources install into the folder of the board style that is
      // active after the decision: its title-derived subfolder, else the
      // shared default resource folder (SND-F10 / PORT-F33).
      const std::wstring & activeStyle = adoptIncoming ? importedBoardStyle : m_boardStyleRaw;
      const std::wstring newBoardFolder = GetBoardResourceFolder( activeStyle );
      const std::wstring targetFolder = newBoardFolder.empty() ? GetDefaultResourceFolder() : newBoardFolder;

      if( !CommitPendingSszResources( pendingResources, targetFolder ) )
      {
        if( !quiet )
        {
          ShowLocalizedMessageBox( m_hwnd, GetLocalizedString( IMPORT_FAILURE_MESSAGE_ID, m_language ), GetLocalizedString( IMPORT_FAILURE_TITLE_ID, m_language ), MB_OK | MB_ICONERROR, m_language );
        }
        return;
      }

      bool replaceExisting = false;
      if( wholeBoard )
      {
        replaceExisting = true;
        if( !restoringBackup )
          ExportCategories( backupPath, true );
      }

      bool adoptedBoardStyle = false;
      if( adoptIncoming )
      {
        m_zoom_factor = 1.0f; // reset zoom to default when adopting a new board style (STY-F54)
        // An adopted title change moves the previous board folder's resources
        // along (merge without overwrite — the just-installed bundled files win).
        if( !m_boardResourceFolder.empty() && !newBoardFolder.empty()
          && _wcsicmp( m_boardResourceFolder.c_str(), newBoardFolder.c_str() ) != 0 )
          MergeMoveFolder( m_boardResourceFolder, newBoardFolder );

        m_boardStyleRaw = importedBoardStyle;
        adoptedBoardStyle = true;
        ApplyBoardStyle(); // also refreshes the resource search folders + engine
      }

      int importedCount = 0;

      if( replaceExisting )
      {
        // delete all existing categories and replace with the imported one
        m_categories.clear();
        m_categories.insert( m_categories.end(), importedCategories.begin(), importedCategories.end() );
        importedCount = (int) importedCategories.size();
      }
      else
      {
        // Import categories one by one, checking for name conflicts and prompting
        while( !importedCategories.empty() )
        {
          // check if the category name does not conflict with existing category names
          bool duplicated = false;
          for( size_t i = 0; i < m_categories.size(); i++ )
          {
            if( m_categories[i].name == importedCategories[0].name )
            {
              duplicated = true;
              std::wstring prompt = GetLocalizedString( IMPORT_CATEGORY_OVERWRITE_MESSAGE1_ID, m_language ) + importedCategories[0].name + GetLocalizedString( IMPORT_CATEGORY_OVERWRITE_MESSAGE2_ID, m_language );
              bool overwrite = quiet || ( ShowLocalizedMessageBox( m_hwnd, prompt.c_str(), GetLocalizedString( IMPORT_CATEGORY_OVERWRITE_TITLE_ID, m_language ), MB_YESNO | MB_ICONQUESTION, m_language ) == IDYES );
              if( overwrite )
              {
                m_categories[i] = importedCategories[0];
                importedCount++;
              }
              else
              {
                // Skip this category and continue with the next one.
              }
              importedCategories.erase( importedCategories.begin() );
              i = m_categories.size(); // break loop
            }
          }

          if( !duplicated )
          {
            importedCount++;
            m_categories.push_back( importedCategories.front() );
            importedCategories.erase( importedCategories.begin() );
          }
        }
      }

      // Something changed if categories were taken OR a new board style was
      // adopted (style-only import). Both cases refresh, persist, force a full
      // erase-redraw so a styled background/separator repaints in place, and
      // confirm — carrying the imported board's title/credits (STY-F57).
      if( importedCount || adoptedBoardStyle )
      {
        SendMessage( m_hwnd, WM_SETREDRAW, FALSE, 0 );
        if( replaceExisting || m_selectedCategoryIndex >= (int) m_categories.size() || m_selectedCategoryIndex < 0 )
          m_selectedCategoryIndex = 0;
        if( adoptedBoardStyle && replaceExisting )
        {
          m_zoom_factor = 1.0f;
          SafeTextResize();
        }
        // ApplyBoardStyle() already done if adoptedBoardStyle
        m_display_text_size = GetTextDimensions( m_hDisplayText ? m_hDisplayText : m_hwnd, EffectiveDisplayText().c_str() );
        CreateCategoryButtons();
        OnCategorySelected( m_selectedCategoryIndex );
        if( m_autoResize )
          AutoResizeWindow();
        SendMessage( m_hwnd, WM_SETREDRAW, TRUE, 0 );
        RedrawWindow( m_hwnd, NULL, NULL, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW );
        UpdateButtonIcons();
        SaveCategories();

        // Title/credits come from the imported file's style (not the local one)
        // so they show even when the user declined to replace an existing style.
        std::wstring successMsg = GetLocalizedString( IMPORT_SUCCESS_MESSAGE_ID, m_language );
        if( !importedBoardStyle.empty() )
        {
          BoardStyle imported;
          ParseBoardStyleList( importedBoardStyle, imported );
          if( !imported.window.title.empty() )   successMsg += L"\n\n" + imported.window.title;
          if( !imported.window.credits.empty() ) successMsg += L"\n" + imported.window.credits;
        }

        if( !quiet )
          ShowLocalizedMessageBox( m_hwnd, successMsg.c_str(), GetLocalizedString( IMPORT_SUCCESS_TITLE_ID, m_language ), MB_OK | MB_ICONINFORMATION, m_language );
        // else
        // TODO: consider displaying a brief toast notification in quiet mode, so the user knows something was imported and needed credits
      }
    }
    else
    {
      if( !quiet )
        ShowLocalizedMessageBox( m_hwnd, GetLocalizedString( IMPORT_FAILURE_MESSAGE_ID, m_language ), GetLocalizedString( IMPORT_FAILURE_TITLE_ID, m_language ), MB_OK | MB_ICONERROR, m_language );
    }
  }
}

void CategoryWindow::ExportCategories( std::wstring filePath, bool quiet, int categoryIndex )
{
  if( categoryIndex < 0 )
    categoryIndex = m_selectedCategoryIndex;

  // When 'quiet' is true, it exports all categories without user prompts or message boxes. 
  // The file path is only requested if not provided but in quiet mode, it sets the export file path automatically to the default boards folder with the suggested name and correct extension (.ssz or .ssc).
  std::vector<Category> singleCategory;
  bool exportAll = quiet || ( categoryIndex < 0 || categoryIndex >= (int) m_categories.size() );
  std::wstring suggestedFileName = GetISODateString() + L" " + ( m_boardStyle.window.title.empty() ? GetUserNameString() : m_boardStyle.window.title ) + L" " + GetLanguageNativeName( m_language );
  if( !exportAll )
  {
    std::wstring prompt = GetLocalizedString( EXPORT_CATEGORY_CONFIRMATION_MESSAGE1_ID, m_language ) + m_categories[categoryIndex].name + GetLocalizedString( EXPORT_CATEGORY_CONFIRMATION_MESSAGE2_ID, m_language );
    if( ShowLocalizedMessageBox( m_hwnd, prompt.c_str(), GetLocalizedString( EXPORT_CATEGORY_CONFIRMATION_TITLE_ID, m_language ), MB_YESNO | MB_ICONQUESTION, m_language ) == IDYES )
    {
      singleCategory.push_back( m_categories[categoryIndex] );
      suggestedFileName = GetISODateString() + L" " + m_categories[categoryIndex].name + L" " + GetLanguageNativeName( m_language );
    }
    else
    {
      exportAll = true;
    }
  }


  suggestedFileName = ReplaceAmpersandLocalized( suggestedFileName, m_language ); // remove & from file name to avoid issues
  suggestedFileName = ReplaceAll( suggestedFileName, L" ", L"_" );

  const std::vector<Category> & toExport = exportAll ? m_categories : singleCategory;
  const std::wstring resourceFolder = GetAppDataCustomFolder( APP_NAME );
  // Auto-pick the bundle format: .ssz when there are icon/audio files to carry,
  // plain .ssc otherwise. The active board's subfolder is searched first so
  // the choice matches what ExportCategoriesToSsz will actually bundle.
  const bool preferSsz = CategoriesHaveBundledResources( toExport, resourceFolder, /*appDataOnly=*/true, m_boardResourceFolder );

  if( filePath.empty() )
  {
    if( quiet )
    {
      // Quiet export: no prompt, just use the default folder and suggested name.
      filePath = GetBoardsFolder() + L"\\" + suggestedFileName + ( preferSsz ? L".ssz" : L".ssc" );
    }
    else
    {
      // Prompt user for file path.
      filePath = PromptExportCategoriesFilePath( m_hwnd, m_language, suggestedFileName, preferSsz ? L"ssz" : L"ssc" );
    }
  }

  if( !filePath.empty() )
  {
    // Honour an explicit extension typed by the user; otherwise use the auto choice.
    bool useSsz;
    if( StringEndsWithCI( filePath, L".ssz" ) ) useSsz = true;
    else if( StringEndsWithCI( filePath, L".ssc" ) ) useSsz = false;
    else useSsz = preferSsz;

    // Export-all carries the board style; export-selected only carries the
    // category's own style (board-style.spec.md STY-F52).
    const std::wstring boardStyleToExport = exportAll ? m_boardStyleRaw : std::wstring();
    const bool exportedOk = useSsz
      ? ExportCategoriesToSsz( toExport, filePath, resourceFolder, /*appDataOnly=*/true, boardStyleToExport, m_boardResourceFolder )
      : ExportCategoriesToFile( toExport, filePath, boardStyleToExport );

    if( !quiet )
      if( exportedOk )
      {
        ShowLocalizedMessageBox( m_hwnd, GetLocalizedString( EXPORT_SUCCESS_MESSAGE_ID, m_language ), GetLocalizedString( EXPORT_SUCCESS_TITLE_ID, m_language ), MB_OK | MB_ICONINFORMATION, m_language );
      }
      else
      {
        ShowLocalizedMessageBox( m_hwnd, GetLocalizedString( EXPORT_FAILURE_MESSAGE_ID, m_language ), GetLocalizedString( EXPORT_FAILURE_TITLE_ID, m_language ), MB_OK | MB_ICONERROR, m_language );
      }
  }
}

void CategoryWindow::ResetZoom()
{
  if( m_zoom_factor != 1.0f )
  {
    m_zoom_factor = 1.0f;
    SafeTextResize();
    RefreshLayout();
    UpdateButtonIcons();
  }
}

void CategoryWindow::ZoomOut()
{
  if( m_zoom_factor > MIN_ZOOM_FACTOR )
  {
    m_zoom_factor = ( int( m_zoom_factor / ZOOM_STEP ) - 1 ) * ZOOM_STEP;
    SafeTextResize();
    RefreshLayout();
    UpdateButtonIcons();
  }
}

void CategoryWindow::ZoomIn()
{
  if( m_zoom_factor < MAX_ZOOM_FACTOR )
  {
    m_zoom_factor = ( int( m_zoom_factor / ZOOM_STEP ) + 1 ) * ZOOM_STEP;
    SafeTextResize();
    RefreshLayout();
    UpdateButtonIcons();
  }
}

// The keyboard's own name for a modifier ("Ctrl", "Strg"...), so the menu's
// shortcut hints match the keys printed on the user's keyboard (CAT-F59).
// Windows reports it in capitals ("CTRL"); menus write it as "Ctrl".
static std::wstring ModifierKeyName( UINT vk, const wchar_t * fallback )
{
  wchar_t name[32] = {};
  const LONG scanCode = (LONG) MapVirtualKey( vk, MAPVK_VK_TO_VSC ) << 16;
  if( !scanCode || GetKeyNameText( scanCode, name, _countof( name ) ) <= 0 )
    return fallback;
  std::wstring result = name;
  if( result.size() > 1 )
    CharLowerBuff( &result[1], (DWORD) result.size() - 1 );
  return result;
}

// "&" would turn the next letter into a menu mnemonic: double it.
static std::wstring EscapeMenuText( const std::wstring & text )
{
  std::wstring escaped;
  escaped.reserve( text.size() );
  for( wchar_t c : text )
  {
    escaped += c;
    if( c == L'&' )
      escaped += L'&';
  }
  return escaped;
}

std::wstring CategoryWindow::BoardMenuTitle() const
{
  const std::wstring & title = m_boardStyle.window.title;
  return title.empty() ? std::wstring( GetLocalizedString( BOARD_INFO_UNTITLED_ID, m_language ) ) : title;
}

// The board entry's label: the title plus the "..." that marks an entry
// opening a box, cut so the entry is never wider than the widest other label.
// A cut title ends in "…" (CAT-F60). Measured in the
// system menu font; every row scales alike with DPI, so the ratio holds.
std::wstring CategoryWindow::FitBoardMenuTitle( const std::vector<std::wstring> & labels ) const
{
  std::wstring title = BoardMenuTitle();
  NONCLIENTMETRICS ncm = {};
  ncm.cbSize = sizeof( NONCLIENTMETRICS );
  HDC hdc = GetDC( NULL );
  HFONT font = SystemParametersInfo( SPI_GETNONCLIENTMETRICS, ncm.cbSize, &ncm, 0 ) ? CreateFontIndirect( &ncm.lfMenuFont ) : NULL;
  if( !hdc || !font )
  {
    if( font ) DeleteObject( font );
    if( hdc ) ReleaseDC( NULL, hdc );
    return title + L"...";
  }
  HGDIOBJ oldFont = SelectObject( hdc, font );
  auto width = [hdc]( const std::wstring & text )
    {
      SIZE size = {};
      GetTextExtentPoint32( hdc, text.c_str(), (int) text.size(), &size );
      return (LONG) size.cx;
    };

  // A menu lays out two columns: every label (with or without a shortcut)
  // shares the label column, and the shortcut column is added beside it. So
  // the title only has to fit the widest other label.
  LONG budget = 0;
  for( const std::wstring & other : labels )
  {
    const LONG labelWidth = width( other );
    if( labelWidth > budget )
      budget = labelWidth;
  }

  std::wstring label = title + L"...";
  if( width( label ) > budget )
  {
    do
    {
      title.pop_back();
      if( !title.empty() && IS_HIGH_SURROGATE( title.back() ) ) // never split an emoji
        title.pop_back();
      // No dangling space, emoji joiner or emoji-style selector before the "…".
      while( !title.empty() && ( title.back() == L' ' || title.back() == 0x200D || title.back() == 0xFE0F ) )
        title.pop_back();
      label = title + L"\x2026...";
    } while( !title.empty() && width( label ) > budget );
  }

  SelectObject( hdc, oldFont );
  DeleteObject( font );
  ReleaseDC( NULL, hdc );
  return label;
}

void CategoryWindow::ShowContextMenu( POINT screenPt, HWND target )
{
  if( !m_hwnd ) return;

  enum: UINT
  {
    CM_BOARD_INFO = 1, CM_PASTE, CM_ZOOM_IN, CM_ZOOM_OUT, CM_ZOOM_RESET,
    CM_HELP, CM_SETTINGS, CM_DWELL, CM_HIDE, CM_EXIT,
    CM_EDIT, CM_MOVE_LEFT, CM_MOVE_RIGHT, CM_ADD, CM_EXPORT_CATEGORY, CM_DELETE
  };

  // Opened from the keyboard: at the focused button, else the window's corner.
  // The focused button is then also the menu's target.
  if( screenPt.x == -1 && screenPt.y == -1 )
  {
    RECT rc = {};
    HWND focus = GetFocus();
    if( !focus || ( focus != m_hwnd && !IsChild( m_hwnd, focus ) ) )
      focus = m_hwnd;
    GetWindowRect( focus, &rc );
    screenPt.x = focus == m_hwnd ? rc.left : ( rc.left + rc.right ) / 2;
    screenPt.y = focus == m_hwnd ? rc.top : ( rc.top + rc.bottom ) / 2;
    target = focus;
  }

  // Which button the menu is for: a category, a phrase of the shown category,
  // or none (the background). The buttons carry their index in their control
  // id (1000 + i categories, 2000 + i phrases of the shown category, as
  // CreateCategoryButtons / CreatePhraseButtons make them). The entries act on
  // it through the index-based calls.
  int targetCategory = -1;
  int targetPhrase = -1;
  if( target && target != m_hwnd && GetParent( target ) == m_hwnd )
  {
    const int id = GetDlgCtrlID( target );
    if( id >= 2000 && m_selectedCategoryIndex >= 0 && m_selectedCategoryIndex < (int) m_categories.size()
      && id - 2000 < (int) m_categories[m_selectedCategoryIndex].phrases.size() )
    {
      targetCategory = m_selectedCategoryIndex;
      targetPhrase = id - 2000;
    }
    else if( id >= 1000 && id < 2000 && id - 1000 < (int) m_categories.size() )
    {
      targetCategory = id - 1000;
    }
  }
  const bool onButton = targetCategory >= 0;
  const bool onPhrase = targetPhrase >= 0;
  // F4-F8 act on the last selection (CAT-F24): their hints are shown only
  // when that is the button the menu is for, so a hint never names a key that
  // would act on something else.
  const bool targetIsSelection = onPhrase
    ? ( targetPhrase == m_selectedPhraseIndex && !m_categorySelectedLast )
    : ( onButton && targetCategory == m_selectedCategoryIndex && m_categorySelectedLast );
  auto keyHint = [targetIsSelection]( const wchar_t * key ) { return targetIsSelection ? std::wstring( key ) : std::wstring(); };
  // "Left" is on screen: under RTL the next item is drawn to the left, as F5 / F6 do.
  const int leftDelta = IsLanguageRTL( m_language ) ? 1 : -1;
  const int targetIndex = onPhrase ? targetPhrase : targetCategory;
  const int siblingCount = onPhrase ? (int) m_categories[targetCategory].phrases.size() : (int) m_categories.size();
  auto canMove = [&]( int delta ) { return onButton && targetIndex + delta >= 0 && targetIndex + delta < siblingCount; };

  HMENU hMenu = CreatePopupMenu();
  if( !hMenu ) return;

  const std::wstring ctrl = ModifierKeyName( VK_CONTROL, L"Ctrl" );
  const std::wstring pasteText = GetLocalizedString( CONTEXT_MENU_PASTE_ID, m_language );
  const std::wstring zoomInText = GetLocalizedString( CONTEXT_MENU_ZOOM_IN_ID, m_language );
  const std::wstring zoomOutText = GetLocalizedString( CONTEXT_MENU_ZOOM_OUT_ID, m_language );
  const std::wstring zoomResetText = GetLocalizedString( CONTEXT_MENU_ZOOM_RESET_ID, m_language );
  const std::wstring helpText = GetLocalizedString( SETTINGS_HELP_BUTTON_ID, m_language );
  const std::wstring settingsText = GetLocalizedString( TRAYICON_SETTINGS_ID, m_language );
  const std::wstring dwellText = GetLocalizedString( TRAYICON_DWELL_ID, m_language );
  const std::wstring hideText = GetLocalizedString( TRAYICON_HIDE_ID, m_language );
  const std::wstring exitText = std::wstring( GetLocalizedString( EXIT_CONFIRM_TITLE_ID, m_language ) ) + L"...";
  const std::wstring editText = std::wstring( GetLocalizedString( CONTEXT_MENU_EDIT_ID, m_language ) ) + L"...";
  const std::wstring moveLeftText = GetLocalizedString( CONTEXT_MENU_MOVE_LEFT_ID, m_language );
  const std::wstring moveRightText = GetLocalizedString( CONTEXT_MENU_MOVE_RIGHT_ID, m_language );
  const std::wstring addText = std::wstring( GetLocalizedString( onPhrase ? ADD_DIALOG_PHRASE_TITLE_ID : ADD_DIALOG_CATEGORY_TITLE_ID, m_language ) ) + L"...";
  const std::wstring exportCategoryText = std::wstring( GetLocalizedString( CONTEXT_MENU_EXPORT_CATEGORY_ID, m_language ) ) + L"...";
  const std::wstring deleteText = std::wstring( GetLocalizedString( onPhrase ? DELETE_PHRASE_CONFIRMATION_TITLE_ID : DELETE_CATEGORY_CONFIRMATION_TITLE_ID, m_language ) ) + L"...";

  std::vector<std::wstring> otherLabels = { pasteText, zoomInText, zoomOutText,
    zoomResetText, helpText, settingsText, dwellText, hideText, exitText, addText };
  if( onButton )
    otherLabels.insert( otherLabels.end(), { editText, moveLeftText, moveRightText, deleteText } );
  if( onButton && !onPhrase )
    otherLabels.push_back( exportCategoryText );
  const std::wstring boardTitle = FitBoardMenuTitle( otherLabels );
  const bool canPaste = m_selectedCategoryIndex >= 0 && m_selectedCategoryIndex < (int) m_categories.size()
    && IsClipboardFormatAvailable( CF_UNICODETEXT );
  const UINT pasteFlags = MF_STRING | ( canPaste ? 0 : MF_GRAYED );
  const UINT zoomInFlags = MF_STRING | ( m_zoom_factor < MAX_ZOOM_FACTOR - ZOOM_STEP / 2 ? 0 : MF_GRAYED );
  const UINT zoomOutFlags = MF_STRING | ( m_zoom_factor > MIN_ZOOM_FACTOR + ZOOM_STEP / 2 ? 0 : MF_GRAYED );
  const UINT zoomResetFlags = MF_STRING | ( m_zoom_factor != 1.0f ? 0 : MF_GRAYED );

  auto item = [&]( UINT flags, UINT id, const std::wstring & text, const std::wstring & keys )
    {
      std::wstring label = EscapeMenuText( text );
      if( !keys.empty() )
        label += L"\t" + keys;
      AppendMenu( hMenu, flags, id, label.c_str() );
    };

  item( MF_STRING, CM_BOARD_INFO, boardTitle, L"" );
  AppendMenu( hMenu, MF_SEPARATOR, 0, NULL );
  if( onButton )
  {
    // In F4-F8 order; Export has no key (F10 exports the whole board) and
    // sits before Delete, which goes last on its own: it destroys data.
    item( MF_STRING, CM_EDIT, editText, keyHint( L"F4" ) );
    item( MF_STRING | ( canMove( leftDelta ) ? 0 : MF_GRAYED ), CM_MOVE_LEFT, moveLeftText, keyHint( L"F5" ) );
    item( MF_STRING | ( canMove( -leftDelta ) ? 0 : MF_GRAYED ), CM_MOVE_RIGHT, moveRightText, keyHint( L"F6" ) );
    item( MF_STRING, CM_ADD, addText, keyHint( L"F7" ) );
    if( !onPhrase )
      item( MF_STRING, CM_EXPORT_CATEGORY, exportCategoryText, L"" );
    AppendMenu( hMenu, MF_SEPARATOR, 0, NULL );
    item( MF_STRING, CM_DELETE, deleteText, keyHint( L"F8" ) );
  }
  else
  {
    // The background: a new category at the end, the only menu route to the
    // first category of an empty board. No hint: F7 adds after the selection.
    item( MF_STRING, CM_ADD, addText, L"" );
  }
  AppendMenu( hMenu, MF_SEPARATOR, 0, NULL );
  item( pasteFlags, CM_PASTE, pasteText, ctrl + L"+V" );
  AppendMenu( hMenu, MF_SEPARATOR, 0, NULL );
  item( zoomOutFlags, CM_ZOOM_OUT, zoomOutText, L"F11" ); // key order: F11 above F12
  item( zoomInFlags, CM_ZOOM_IN, zoomInText, L"F12" );
  item( zoomResetFlags, CM_ZOOM_RESET, zoomResetText, ctrl + L"+0" );
  AppendMenu( hMenu, MF_SEPARATOR, 0, NULL );
  item( MF_STRING, CM_HELP, helpText, L"F1" );
  item( MF_STRING, CM_SETTINGS, settingsText, L"F2" );
  item( MF_STRING, CM_DWELL, dwellText, L"F3" );
  AppendMenu( hMenu, MF_SEPARATOR, 0, NULL );
  item( MF_STRING, CM_HIDE, hideText, L"Esc" );
  item( MF_STRING, CM_EXIT, exitText, L"" );

  // The menu needs its owner in the foreground to close when the user clicks
  // elsewhere. TPM_RETURNCMD: the choice is handled here, not as WM_COMMAND,
  // so menu ids can never collide with the button ids (CAT-N01).
  SetForegroundWindow( m_hwnd );
  const UINT tpmFlags = TPM_RETURNCMD | TPM_RIGHTBUTTON | ( IsLanguageRTL( m_language ) ? TPM_LAYOUTRTL | TPM_RIGHTALIGN : TPM_LEFTALIGN );
  const UINT choice = (UINT) TrackPopupMenu( hMenu, tpmFlags, screenPt.x, screenPt.y, 0, m_hwnd, NULL );
  DestroyMenu( hMenu );

  // Help / Settings / Gaze / Exit belong to the main window, exactly as F1 /
  // F2 / F3 and the tray menu reach them; posted so this menu has fully closed.
  HWND mainHwnd = m_mainWindow ? m_mainWindow->GetHwnd() : NULL;
  auto postToMain = [mainHwnd]( UINT id )
    {
      if( mainHwnd )
        PostMessage( mainHwnd, WM_COMMAND, MAKEWPARAM( id, 0 ), 0 );
    };

  // The per-button entries open dialogs and prompts: keep the window from
  // hiding while they have the focus, as the F4-F8 wrappers do.
  const bool previousMinimize = m_minimizeWhenLosingFocus;
  if( choice >= CM_EDIT && choice <= CM_DELETE )
    m_minimizeWhenLosingFocus = false;

  switch( choice )
  {
    case CM_BOARD_INFO: ShowBoardInfo(); break;
    case CM_EDIT:
      if( onPhrase ) EditPhrase( targetCategory, targetPhrase );
      else           EditCategory( targetCategory );
      break;
    case CM_MOVE_LEFT:
    case CM_MOVE_RIGHT:
    {
      const int delta = choice == CM_MOVE_LEFT ? leftDelta : -leftDelta;
      if( onPhrase ) MovePhraseOnePosition( targetCategory, targetPhrase, delta );
      else           MoveCategoryOnePosition( targetCategory, delta );
      break;
    }
    case CM_ADD:
      if( onPhrase ) AddAfterPhrase( targetCategory, targetPhrase );
      else           AddAfterCategory( targetCategory ); // -1 (background): at the end
      break;
    case CM_EXPORT_CATEGORY: ExportCategories( L"", false, targetCategory ); break;
    case CM_DELETE:
      if( onPhrase ) DeletePhrase( targetCategory, targetPhrase );
      else           DeleteCategory( targetCategory );
      break;
    case CM_PASTE:      PasteClipboardAsPhrases(); break;
    case CM_ZOOM_IN:    ZoomIn(); break;
    case CM_ZOOM_OUT:   ZoomOut(); break;
    case CM_ZOOM_RESET: ResetZoom(); break;
    case CM_HELP:       postToMain( ID_HELP_OPEN ); break;
    case CM_SETTINGS:   postToMain( ID_SETTINGS_OPEN ); break;
    case CM_DWELL:      postToMain( ID_DWELL_OPEN ); break;
    case CM_HIDE:
      ShowWindow( m_hwnd, SW_HIDE );
      if( m_mainWindow )
        m_mainWindow->OnCategoryWindowHidden();
      break;
    case CM_EXIT:       postToMain( ID_TRAY_EXIT ); break; // asks first (SET-F33)
    default: break;     // dismissed
  }
  m_minimizeWhenLosingFocus = previousMinimize;
}

void CategoryWindow::ShowBoardInfo()
{
  size_t phraseCount = 0;
  for( const Category & category : m_categories )
    phraseCount += category.phrases.size();

  std::wstring text = BoardMenuTitle() + L"\n";
  if( !m_boardStyle.window.credits.empty() )
    text += std::wstring( L"\n" ) + GetLocalizedString( BOARD_INFO_CREDITS_LABEL_ID, m_language ) + L" " + m_boardStyle.window.credits;
  text += std::wstring( L"\n" ) + GetLocalizedString( SETTINGS_LANGUAGE_LABEL_ID, m_language ) + L" " + GetLanguageNativeName( m_language );
  text += std::wstring( L"\n" ) + GetLocalizedString( BOARD_INFO_CATEGORIES_LABEL_ID, m_language ) + L" " + std::to_wstring( m_categories.size() );
  text += std::wstring( L"\n" ) + GetLocalizedString( BOARD_INFO_PHRASES_LABEL_ID, m_language ) + L" " + std::to_wstring( phraseCount );

  bool previousValue = m_minimizeWhenLosingFocus;
  m_minimizeWhenLosingFocus = false; // keep the window visible behind the box
  ShowLocalizedMessageBox( m_hwnd, text.c_str(), GetLocalizedString( BOARD_INFO_TITLE_ID, m_language ), MB_OK | MB_ICONINFORMATION, m_language );
  m_minimizeWhenLosingFocus = previousValue;
}

void CategoryWindow::SafeTextResize()
{
  // Fonts are rebuilt from the styled properties x the current zoom factor and
  // re-applied to every live control before the old handles are deleted.
  RebuildFonts();
}

void CategoryWindow::OnPhraseSelected( int phraseIndex )
{
  if( m_selectedCategoryIndex >= 0 && m_selectedCategoryIndex < (int) m_categories.size() )
  {
    const Category & selectedCategory = m_categories[m_selectedCategoryIndex];

    if( phraseIndex >= 0 && phraseIndex < (int) selectedCategory.phrases.size() )
    {
      const Phrase & selectedPhrase = selectedCategory.phrases[phraseIndex];
      m_selectedPhraseIndex = phraseIndex;
      m_categorySelectedLast = false;

      if( m_mainWindow )
      {
        // Set the text to be played in the main window, using a special format if it's an audio file then USE AUDIO FILE NAME INSTEAD OF TEXT between SOUND_NOTE_DELIMITER to indicate it's an audio file
        m_mainWindow->SetEditControlText( selectedPhrase.audioFile.empty() ? ( selectedPhrase.text ) : ( SOUND_NOTE_DELIMITER + selectedPhrase.audioFile + SOUND_NOTE_DELIMITER ) );
      }
    }

    m_categoryButtons[m_selectedCategoryIndex].SetFocus();
  }
}