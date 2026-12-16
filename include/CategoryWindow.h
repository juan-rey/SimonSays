/*
   CategoryWindow.h: CategoryWindow class header file.

   Copyright 2025-2026 Juan Rey Saura

   This file is part of SimonSays – Simply Speak (Text-to-Speech Utility).

   This software is a copyrighted work licensed under the Open Software License version 3.0
   Please consult the file "LICENSE" for details.
*/
#ifndef CategoryWindow_h
#define CategoryWindow_h

#include "MainWindow.h"
#include "stdafx.h"
#include "RegistryManager.h"
#include "SSButton.h"
#include "BoardStyle.h"

#define CATEGORY_BUTTON_WIDTH 120
#define CATEGORY_BUTTON_HEIGHT 45
#define CATEGORY_BUTTON_MARGIN 10
#define PHRASE_BUTTON_WIDTH CATEGORY_BUTTON_WIDTH
#define PHRASE_BUTTON_HEIGHT CATEGORY_BUTTON_HEIGHT
#define PHRASE_BUTTON_MARGIN CATEGORY_BUTTON_MARGIN

#define NORMAL_BUTTON_STYLE ( WS_TABSTOP | WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON | BS_MULTILINE )
#define FLAT_BUTTON_STYLE ( NORMAL_BUTTON_STYLE | BS_FLAT )


class MainWindow;

class CategoryWindow
{
public:
  CategoryWindow( MainWindow * mainWindow, bool rememberWindowSize = true, bool minimizeWhenLosingFocus = true, bool autoResize = false );
  ~CategoryWindow();

  bool Create( HINSTANCE hInstance );
  void UpdateCategories( const std::vector<Category> & categories, std::wstring language, int selectedCategory = -1, const std::wstring & boardStyle = L"" );
  bool IsVisible();
  void Show();
  void Hide();
  void EditCategory( int categoryIndex );
  void EditPhrase( int categoryIndex, int phraseIndex );
  void EditLastSelection();
  void EditBoardStyle();
  void DeleteCategory( int categoryIndex );
  void DeletePhrase( int categoryIndex, int phraseIndex );
  void DeleteLastSelection();
  void DeleteAllCategories();
  void MoveCategoryOnePosition( int categoryIndex, int delta );
  void MovePhraseOnePosition( int categoryIndex, int phraseIndex, int delta );
  void MoveSelection( int delta );
  void AddAfterCategory( int categoryIndex );
  void AddAfterPhrase( int categoryIndex, int phraseIndex );
  void AddAfterSelection();
  void ImportCategories( std::wstring filePath = L"", bool quiet = false );
  // A .ssc/.ssz that arrives from outside the app (dropped, or opened from
  // Explorer / the command line): asks first, then ImportCategories on Yes
  // (import-export.spec.md PORT-F13/F15).
  void ProcessSSFile( const std::wstring & filePath );
  void ExportCategories( std::wstring filePath = L"", bool quiet = false, int categoryIndex = -1 );
  void ZoomIn();
  void ZoomOut();
  void ResetZoom();
  void SetMinimizeWhenLosingFocus( bool minimize ) { m_minimizeWhenLosingFocus = minimize; }
  void SetRememberWindowSize( bool rememberSize ) { m_rememberWindowSize = rememberSize; }
  void SetAutoResize( bool autoResize ) { m_autoResize = autoResize; }
  // The right-click menu follows "Show quick access buttons and menu" (CAT-F59, SET-F51).
  void SetShowContextMenu( bool show ) { m_showContextMenu = show; }
  static LRESULT CALLBACK WindowProc( HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam );
  HWND GetHwnd() const { return m_hwnd; }
  // Moves the window next to the bar, away from the taskbar's edge, inside the
  // work area (taskbar.spec.md TBR-F30), at the size it was given, made smaller
  // only where the work area is smaller. Unless forced (the taskbar changed
  // edge) a window the user dragged this session stays put; when the work area
  // changed (workChanged) it goes where it was dragged to, kept inside it.
  void PlaceNextToBar( bool force, bool workChanged = false );

private:
  void RefreshLayout();
  void LayoutCalcs();
  void AutoResizeWindow();
  POINT PositionNextToBar( int width, int height ) const; // TBR-F30
  // Board & category styles (docs/specs/board-style.spec.md §6.5):
  // ApplyBoardStyle parses m_boardStyleRaw and refreshes window colors/DWM,
  // separator brush, button metrics/configs/styles, and fonts.
  void ApplyBoardStyle();
  // Rebuilds m_icoFileFolders: board resource subfolder (when any) first, then
  // app-data root, working dir, exe dir (import-export.spec.md lookup order).
  void RebuildResourceSearchFolders();
  void UpdatePhraseMetricsForCategory( int categoryIndex );
  void UpdateSeparatorStyles();
  void RebuildFonts();
  // Text shown in the strip between the separators: the board's caption when
  // set, otherwise the localized shortcuts hint (STY-F56).
  std::wstring EffectiveDisplayText() const;
  HFONT CreateStyledFont( const StyleProps & props, bool bold ) const;
  SSButtonConfig CategoryButtonConfigFor( size_t categoryIndex ) const;
  StyleProps PhrasePropsForCategory( int categoryIndex ) const;
  void CreateCategoryButtons();
  void UpdateButtonIcons();
  void UpdatePhraseButtonIcons();
  void SafeTextResize();
  void CreatePhraseButtons( const Category & category );
  void OnCategorySelected( int categoryIndex );
  void OnPhraseSelected( int phraseIndex );
  // isCategory picks the dialog's category or phrase title and label.
  bool ShowEditDialog( std::wstring & text, bool isCategory, bool add = false );
  // Bulk entry from text (categories-phrases.spec.md CAT-F52..F56): Ctrl+V adds
  // the clipboard's paragraphs as phrases after the selected phrase; a dropped
  // .txt file becomes a new category named after the file. Both preview first.
  void PasteClipboardAsPhrases();
  void AddCategoriesFromDroppedFiles( HDROP hDrop );
  bool AddCategoryFromTextFile( const std::wstring & filePath );
  // Dropped .wav/.mp3 → one sound phrase per file after a preview, the files
  // copied into the board's resource folder (CAT-F57/F58).
  void AddSoundPhrasesFromFiles( const std::vector<std::wstring> & filePaths );
  bool ShowTextPreviewDialog( const std::wstring & message, const std::vector<Phrase> & phrases );
  static INT_PTR CALLBACK TextPreviewDialogProc( HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam );
  // Persists the model and, on failure, warns the user that the edit may be
  // lost (CAT-N03/N08). Every edit path saves through this rather than calling
  // RegistryManager directly, so a failure can never pass unnoticed.
  bool SaveCategories();
  // Right-click / Shift+F10 menu (CAT-F59). screenPt is where to open it;
  // { -1, -1 } (keyboard) opens it at the focused button, or the window.
  void ShowContextMenu( POINT screenPt, HWND target ); // target: the button clicked, or NULL / m_hwnd for the background
  // Board title, credits, language and counts in a message box (CAT-F60).
  void ShowBoardInfo();
  std::wstring BoardMenuTitle() const;
  std::wstring FitBoardMenuTitle( const std::vector<std::wstring> & labels ) const;
  static INT_PTR CALLBACK EditDialogProc( HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam );

  HWND m_hwnd = NULL;
  HINSTANCE m_hInstance = NULL;
  MainWindow * m_mainWindow;
  HWND m_hVerticalSeparatorL = NULL;
  HWND m_hVerticalSeparatorR = NULL;
  HWND m_hDisplayText = NULL;
  HFONT m_hCategoryButtonFont = NULL;
  HFONT m_hSelectedCategoryButtonFont = NULL;
  HFONT m_hPhraseButtonFont = NULL;
  HFONT m_hDisplayTextFont = NULL;
  COLORREF m_textColor = RGB( 0, 0, 0 );
  COLORREF m_effectiveBgColor = RGB( 0, 0, 0 ); // styled board background, or taskbar color
  HBRUSH m_backgroundBrush = NULL;
  HBRUSH m_separatorBrush = NULL; // only when separator-color is styled (STY-F42)

  std::wstring m_language;
  std::wstring m_boardStyleRaw; // raw $$board style list; re-emitted on every save (board-style.spec.md)
  bool m_minimizeWhenLosingFocus;
  bool m_rememberWindowSize;
  bool m_autoResize = false;
  bool m_showContextMenu = true;  // CAT-F59, set from the quick access setting
  bool m_movedByUser = false;     // dragged this session: stop following the bar (TBR-F30)
  POINT m_draggedTo = {};         // where it was dragged to, while m_movedByUser
  RECT m_sizeMoveStartRect = {};  // window rect at WM_ENTERSIZEMOVE
  // The size the window was given: at start, by the user from its frame, or
  // by auto-fit. It has this size wherever the work area allows; a smaller
  // work area (another program's strip) makes it smaller only for a while
  // (TBR-F30), and this is the size remembered (CAT-F41).
  SIZE m_givenSize = {};
  bool m_rtlLayout = false;
  std::vector<Category> m_categories;
  std::vector<SSButton> m_categoryButtons;
  std::vector<SSButton> m_phraseButtons;
  int m_selectedCategoryIndex = -1;
  bool m_categorySelectedLast = true;
  bool m_saveFailureReported = false; // warn once per run of failures (CAT-N08)
  int m_selectedPhraseIndex = -1;
  BoardStyle m_boardStyle;                 // parsed from m_boardStyleRaw
  SSButtonConfig m_categoryButtonConfig;   // board-level; per-category colors layered in CategoryButtonConfigFor
  SSButtonConfig m_phraseButtonConfig;     // effective for the selected category
  DWORD m_categoryButtonStyle = NORMAL_BUTTON_STYLE; // + styled BS_* alignment flags
  DWORD m_phraseButtonStyle = NORMAL_BUTTON_STYLE;

  std::vector<std::wstring> m_icoFileFolders;
  std::wstring m_boardResourceFolder; // title-derived subfolder of the active board style; empty = none

  int m_category_button_width = CATEGORY_BUTTON_WIDTH;
  int m_category_button_height = CATEGORY_BUTTON_HEIGHT;
  int m_category_button_margin = CATEGORY_BUTTON_MARGIN;
  int m_default_window_width = 3 * ( CATEGORY_BUTTON_WIDTH + CATEGORY_BUTTON_MARGIN ) + CATEGORY_BUTTON_MARGIN + 14;
  int m_default_window_height = 494;
  int m_phrase_button_width = PHRASE_BUTTON_WIDTH;
  int m_phrase_button_height = PHRASE_BUTTON_HEIGHT;
  int m_phrase_button_margin = PHRASE_BUTTON_MARGIN;

  float m_zoom_factor = 1.0f;

  inline int real_category_button_width() const { return static_cast<int>( m_category_button_width * m_zoom_factor ); }
  inline int real_category_button_height() const { return static_cast<int>( m_category_button_height * m_zoom_factor ); }
  inline int real_category_button_margin() const { return static_cast<int>( m_category_button_margin * m_zoom_factor ); }
  inline int real_phrase_button_width() const { return static_cast<int>( m_phrase_button_width * m_zoom_factor ); }
  inline int real_phrase_button_height() const { return static_cast<int>( m_phrase_button_height * m_zoom_factor ); }
  inline int real_phrase_button_margin() const { return static_cast<int>( m_phrase_button_margin * m_zoom_factor ); }

  int m_categories_per_row = 1;
  int m_free_inner_category_buttons_margin = 0;
  int m_vertical_separator_y = m_category_button_margin + m_category_button_height + m_category_button_margin;
  int m_vertical_separator_width = m_category_button_width;
  int m_phrase_buttons_start_y = ( 2 * m_category_button_margin ) + 2 + ( 1 * ( m_category_button_height + m_category_button_margin ) );
  int m_phrases_per_row = 1;
  int m_free_inner_phrase_buttons_margin = 0;
  SIZE m_display_text_size = { 0, 0 };
  int m_display_text_y = m_phrase_buttons_start_y + ( 2 * m_phrase_button_margin ) + ( 1 * ( m_phrase_button_height + m_phrase_button_margin ) );
  int m_display_text_x = m_category_button_margin;
};

#endif // CategoryWindow_h