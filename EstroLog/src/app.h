/*
 * EstroLog - a small, local-first estrogen diary for MtF HRT.
 *
 * The application is written in C17 and uses only Win32 + GDI.
 */
#ifndef ESTROLOG_APP_H
#define ESTROLOG_APP_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#define NOMINMAX
#include <windows.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#define APP_NAME        L"EstroLog"
#define APP_TITLE       L"EstroLog · 雌激素小窝"
#define APP_VERSION     L"1.0.0"
#define APP_TAGLINE     L"MtF HRT · 猫猫的雌激素小窝"

#define MAX_MED          64
#define MAX_UNIT         16
#define MAX_ROUTE        32
#define MAX_NOTE         256
#define MAX_ENTRIES      8192
#define MED_PRESET_COUNT 8

typedef struct {
    int     id;
    int     year;
    int     month;
    int     day;
    int     hour;
    int     minute;
    wchar_t med[MAX_MED];
    double  amount;
    wchar_t unit[MAX_UNIT];
    wchar_t route[MAX_ROUTE];
    wchar_t note[MAX_NOTE];
} DoseEntry;

typedef struct {
    const wchar_t *name;
    const wchar_t *unit;
    const wchar_t *route;
} MedPreset;

typedef struct {
    int    total;
    int    todayCount;
    int    todayEntries;
    int    days7;
    int    streak;
    int    longestStreak;
    int    last30Count;
    int    last30Days;
    int    totalDays;
    double averagePerRecordedDay;
} Stats;

typedef enum {
    VIEW_DASHBOARD = 0,
    VIEW_RECORDS,
    VIEW_TRENDS,
    VIEW_SETTINGS,
    VIEW_COUNT
} View;

typedef enum {
    FILTER_MONTH = 0,
    FILTER_ALL
} RecordFilter;

typedef enum {
    DROPDOWN_NONE = 0,
    DROPDOWN_PRESET,
    DROPDOWN_UNIT,
    DROPDOWN_ROUTE
} DropdownKind;

typedef enum {
    CONFIRM_NONE = 0,
    CONFIRM_DELETE_ENTRY,
    CONFIRM_CLEAR_ALL
} ConfirmKind;

/* Every interactive area on the main window has a stable hit kind. */
typedef enum {
    HIT_NONE = 0,
    HIT_NAV,
    HIT_ADD,
    HIT_RECENT_ROW,
    HIT_RECENT_ALL,
    HIT_RECORD_ROW,
    HIT_FILTER_PREV,
    HIT_FILTER_NEXT,
    HIT_FILTER_MODE,
    HIT_FILTER_TODAY,
    HIT_VIEW_SCROLL_TRACK,
    HIT_VIEW_SCROLL_THUMB,
    HIT_RECORD_SCROLL_TRACK,
    HIT_RECORD_SCROLL_THUMB,
    HIT_THEME,
    HIT_EXPORT,
    HIT_OPEN_FOLDER,
    HIT_CLEAR_DATA,
    HIT_MODAL_CLOSE,
    HIT_MODAL_SAVE,
    HIT_MODAL_CANCEL,
    HIT_MODAL_DELETE,
    HIT_QUICK_TODAY,
    HIT_QUICK_YESTERDAY,
    HIT_PRESET_BUTTON,
    HIT_UNIT_BUTTON,
    HIT_ROUTE_BUTTON,
    HIT_CONFIRM_YES,
    HIT_CONFIRM_NO
} HitKind;

typedef struct {
    HitKind kind;
    int     index;
} Hit;

typedef struct {
    COLORREF bg;
    COLORREF bgTop;
    COLORREF bgBottom;
    COLORREF sidebar;
    COLORREF card;
    COLORREF cardAlt;
    COLORREF field;
    COLORREF border;
    COLORREF borderStrong;
    COLORREF text;
    COLORREF textSoft;
    COLORREF textMuted;
    COLORREF textFaint;
    COLORREF accent;
    COLORREF accentHover;
    COLORREF accentSoft;
    COLORREF accentDeep;
    COLORREF lavender;
    COLORREF success;
    COLORREF warning;
    COLORREF danger;
    COLORREF dangerSoft;
    COLORREF grid;
    COLORREF chartDim;
    COLORREF navSel;
    COLORREF overlay;
    COLORREF todayTop;
    COLORREF todayBottom;
    COLORREF onAccent;
    COLORREF onAccentMuted;
    COLORREF onButton;
    bool     dark;
} Theme;

typedef struct {
    RECT content;
    RECT nav[VIEW_COUNT];
    RECT addBtn;
    RECT viewScrollTrack;
    RECT viewScrollThumb;
    bool hasViewScroll;

    RECT statCards[4];
    RECT chartCard;
    RECT recentCard;
    RECT recentRows[10];
    int  recentIds[10];
    int  recentCount;
    RECT recentAll;

    RECT trendChartCard;
    RECT heatmapCard;
    RECT medsCard;

    RECT appearanceCard;
    RECT themeToggle;
    RECT dataCard;
    RECT exportBtn;
    RECT folderBtn;
    RECT clearBtn;
    RECT aboutCard;

    RECT filterPrev;
    RECT filterNext;
    RECT filterMode;
    RECT filterToday;
    RECT recordList;
    RECT recordRows[24];
    int  recordIds[24];
    int  recordCount;
    RECT recordScrollTrack;
    RECT recordScrollThumb;

    RECT panel;
    RECT modalClose;
    RECT modalTitle;
    RECT modalSubtitle;
    RECT fDate;
    RECT fTime;
    RECT fMed;
    RECT fDose;
    RECT fNote;
    RECT bPreset;
    RECT bUnit;
    RECT bRoute;
    RECT quickToday;
    RECT quickYesterday;
    RECT errorRect;
    RECT modalSave;
    RECT modalCancel;
    RECT modalDelete;

    RECT confirmPanel;
    RECT confirmYes;
    RECT confirmNo;

    int  contentHeight;
} UiLayout;

typedef struct App {
    HINSTANCE inst;
    HWND      hwnd;
    HICON     icon;
    UINT      dpi;
    int       width;
    int       height;

    Theme     theme;
    View      view;
    bool      running;

    DoseEntry *entries;
    int        entryCount;
    int        entryCapacity;
    int        nextId;

    wchar_t dataDir[MAX_PATH];
    wchar_t dataFile[MAX_PATH];
    wchar_t settingsFile[MAX_PATH];
    wchar_t dataRoot[MAX_PATH];

    int viewScroll;
    int viewScrollMax;
    int recordScroll;
    int recordScrollMax;

    bool scrollDragging;
    int  scrollDragKind;       /* 1 = page, 2 = records */
    int  scrollDragStartY;
    int  scrollDragStartValue;

    bool        editorOpen;
    int         editId;
    int         unitSel;
    int         routeSel;
    wchar_t     errorText[256];

    DropdownKind dropdown;
    RECT         dropdownAnchor;
    wchar_t      dropdownItems[12][80];
    int          dropdownCount;
    int          dropdownHover;
    HWND         hwndDropdown;

    HWND editDate;
    HWND editTime;
    HWND editMed;
    HWND editDose;
    HWND editNote;

    ConfirmKind confirm;
    int         confirmId;

    wchar_t   toast[256];
    ULONGLONG toastUntil;
    int       lastMinute;

    Hit  hover;
    bool mouseTracking;

    RecordFilter filter;
    int          filterYear;
    int          filterMonth;

    HFONT fH1;
    HFONT fH2;
    HFONT fH3;
    HFONT fBody;
    HFONT fSmall;
    HFONT fTiny;
    HFONT fDisplay;
    HFONT fStat;
    HFONT fBtn;
    HFONT fEdit;
    HFONT fLogo;

    HBRUSH brField;
    HBRUSH brAccentSoft;
    HBRUSH brCard;
    HBRUSH brSidebar;

    UiLayout layout;
} App;

extern const MedPreset kMedPresets[MED_PRESET_COUNT];
extern const wchar_t *kUnits[];
extern const int kUnitCount;
extern const wchar_t *kRoutes[];
extern const int kRouteCount;

/* ---------- data.c ---------- */
void  data_init(App *app);
bool  data_load(App *app);
bool  data_save(App *app);
void  data_free(App *app);
bool  data_add(App *app, const DoseEntry *entry);
bool  data_update(App *app, int id, const DoseEntry *entry);
bool  data_delete(App *app, int id);
int   data_find(const App *app, int id);
int   data_find_index_by_day(const App *app, int dayIndex, int occurrence);
void  data_sort(App *app);
void  data_clear(App *app);
bool  data_export_csv(App *app, const wchar_t *path);
void  settings_load(App *app);
void  settings_save(const App *app);
void  stats_compute(const App *app, Stats *out);
int   entries_on_day(const App *app, int dayIndex);
int   entry_day(const DoseEntry *entry);

int   date_to_days(int y, int m, int d);
void  days_to_date(int z, int *y, int *m, int *d);
void  date_today(int *y, int *m, int *d);
void  date_add_days(int y, int m, int d, int delta, int *oy, int *om, int *od);
int   date_weekday(int y, int m, int d);       /* 0 = Sunday */
bool  date_valid(int y, int m, int d);
int   days_in_month(int y, int m);
void  time_now(int *h, int *m);
void  format_date_cn(const wchar_t *prefix, int y, int m, int d, wchar_t *buf, size_t cap);
void  format_date_short(int y, int m, int d, wchar_t *buf, size_t cap);
const wchar_t *weekday_cn(int weekday);
const wchar_t *month_name_cn(int month);
bool  parse_amount_text(const wchar_t *text, double *out);
void  format_amount(double value, wchar_t *buf, size_t cap);
void  copy_text(wchar_t *dst, size_t cap, const wchar_t *src);
bool  parse_date_text(const wchar_t *text, int *y, int *m, int *d);
bool  parse_time_text(const wchar_t *text, int *h, int *m);

/* ---------- ui.c ---------- */
void ui_create_fonts(App *app);
void ui_destroy_fonts(App *app);
void ui_apply_theme(App *app);
void ui_init(App *app);
void ui_destroy(App *app);
void ui_layout(App *app);
void ui_paint(App *app, HDC dc, int width, int height);
Hit  ui_hit_test(App *app, int x, int y);
void ui_on_click(App *app, int x, int y);
void ui_on_mouse_move(App *app, int x, int y);
void ui_on_mouse_leave(App *app);
void ui_on_wheel(App *app, int delta);
void ui_open_editor(App *app, int entryId);
void ui_close_editor(App *app);
bool ui_save_editor(App *app);
void ui_place_editor_controls(App *app);
void ui_editor_cycle_focus(App *app, bool backwards);
void ui_confirm(App *app, ConfirmKind kind, int id);
void ui_confirm_accept(App *app);
void ui_cancel_confirm(App *app);
void ui_show_toast(App *app, const wchar_t *fmt, ...);
void ui_tick(App *app);
void ui_set_theme(App *app, bool dark);
void ui_toggle_theme(App *app);
void ui_open_dropdown(App *app, DropdownKind kind, RECT anchor);
void ui_close_dropdown(App *app);
void ui_dropdown_paint(App *app, HWND hwnd, HDC dc);
void ui_dropdown_click(App *app, int x, int y);
void ui_dropdown_move(App *app, int x, int y);
void ui_apply_dropdown_choice(App *app, int index);
void ui_update_window_title(App *app);
void ui_after_data_change(App *app);
int  ui_scale(const App *app, int value);

#endif /* ESTROLOG_APP_H */
