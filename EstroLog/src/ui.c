#include "app.h"

#include <commdlg.h>
#include <dwmapi.h>
#include <math.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <wchar.h>
#include <stdarg.h>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "msimg32.lib")

/* ------------------------------------------------------------------------- */
/* Geometry, colour and drawing helpers                                      */
/* ------------------------------------------------------------------------- */

static RECT RECT_MAKE(int l, int t, int r, int b)
{
    RECT rc = { l, t, r, b };
    return rc;
}

static int rect_w(RECT r) { return r.right - r.left; }
static int rect_h(RECT r) { return r.bottom - r.top; }

static RECT rect_inset(RECT r, int d)
{
    r.left += d;
    r.top += d;
    r.right -= d;
    r.bottom -= d;
    return r;
}

static RECT rect_offset(RECT r, int dx, int dy)
{
    r.left += dx;
    r.right += dx;
    r.top += dy;
    r.bottom += dy;
    return r;
}

static bool hit_rect(RECT r, int x, int y)
{
    POINT p = { x, y };
    return PtInRect(&r, p) != FALSE;
}

static COLORREF mix_color(COLORREF a, COLORREF b, int percent_b)
{
    if (percent_b < 0) percent_b = 0;
    if (percent_b > 100) percent_b = 100;
    int ar = GetRValue(a), ag = GetGValue(a), ab = GetBValue(a);
    int br = GetRValue(b), bg = GetGValue(b), bb = GetBValue(b);
    return RGB(ar + (br - ar) * percent_b / 100,
               ag + (bg - ag) * percent_b / 100,
               ab + (bb - ab) * percent_b / 100);
}

int ui_scale(const App *app, int value)
{
    return MulDiv(value, (int)app->dpi, 96);
}

static void fill_rect(HDC dc, RECT r, COLORREF color)
{
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &r, brush);
    DeleteObject(brush);
}

static void fill_round(HDC dc, RECT r, int radius, COLORREF color)
{
    HBRUSH brush = CreateSolidBrush(color);
    HPEN pen = CreatePen(PS_SOLID, 1, color);
    HGDIOBJ old_brush = SelectObject(dc, brush);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius * 2, radius * 2);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(brush);
    DeleteObject(pen);
}

static void stroke_round(HDC dc, RECT r, int radius, COLORREF color, int width)
{
    HPEN pen = CreatePen(PS_SOLID, width, color);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius * 2, radius * 2);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
}

static void draw_line(HDC dc, int x1, int y1, int x2, int y2, COLORREF color, int width)
{
    HPEN pen = CreatePen(PS_SOLID, width, color);
    HGDIOBJ old = SelectObject(dc, pen);
    MoveToEx(dc, x1, y1, NULL);
    LineTo(dc, x2, y2);
    SelectObject(dc, old);
    DeleteObject(pen);
}

static void draw_dashed_line(HDC dc, int x1, int y1, int x2, int y2, COLORREF color, int width)
{
    HPEN pen = CreatePen(PS_DASH, width, color);
    HGDIOBJ old = SelectObject(dc, pen);
    MoveToEx(dc, x1, y1, NULL);
    LineTo(dc, x2, y2);
    SelectObject(dc, old);
    DeleteObject(pen);
}

static void fill_alpha_rect(HDC dc, RECT r, COLORREF color, BYTE alpha)
{
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, 1, 1);
    HGDIOBJ old = SelectObject(mem, bmp);
    RECT one = { 0, 0, 1, 1 };
    fill_rect(mem, one, color);
    BLENDFUNCTION blend = { AC_SRC_OVER, 0, alpha, 0 };
    AlphaBlend(dc, r.left, r.top, rect_w(r), rect_h(r), mem, 0, 0, 1, 1, blend);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

static void draw_text(HDC dc, const wchar_t *text, RECT r, HFONT font, COLORREF color, UINT flags)
{
    if (!text || !*text) {
        return;
    }
    HGDIOBJ old_font = SelectObject(dc, font);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, text, -1, &r, flags | DT_NOPREFIX);
    SelectObject(dc, old_font);
}

static int text_width(HDC dc, HFONT font, const wchar_t *text)
{
    if (!text || !*text) {
        return 0;
    }
    HGDIOBJ old = SelectObject(dc, font);
    SIZE size = { 0, 0 };
    GetTextExtentPoint32W(dc, text, (int)wcslen(text), &size);
    SelectObject(dc, old);
    return size.cx;
}

static void draw_text_right(HDC dc, const wchar_t *text, RECT r, HFONT font, COLORREF color)
{
    draw_text(dc, text, r, font, color, DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_END_ELLIPSIS);
}

static void draw_text_center(HDC dc, const wchar_t *text, RECT r, HFONT font, COLORREF color)
{
    draw_text(dc, text, r, font, color, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_END_ELLIPSIS);
}

static void draw_card(App *app, HDC dc, RECT r)
{
    int radius = ui_scale(app, 18);
    fill_round(dc, r, radius, app->theme.card);
    stroke_round(dc, r, radius, app->theme.border, 1);
}

static void fill_gradient_v(HDC dc, RECT r, COLORREF top, COLORREF bottom)
{
    TRIVERTEX vert[2];
    vert[0].x = r.left;
    vert[0].y = r.top;
    vert[0].Red = (COLOR16)(GetRValue(top) << 8);
    vert[0].Green = (COLOR16)(GetGValue(top) << 8);
    vert[0].Blue = (COLOR16)(GetBValue(top) << 8);
    vert[0].Alpha = 0;
    vert[1].x = r.right;
    vert[1].y = r.bottom;
    vert[1].Red = (COLOR16)(GetRValue(bottom) << 8);
    vert[1].Green = (COLOR16)(GetGValue(bottom) << 8);
    vert[1].Blue = (COLOR16)(GetBValue(bottom) << 8);
    vert[1].Alpha = 0;
    GRADIENT_RECT gr = { 0, 1 };
    GradientFill(dc, vert, 2, &gr, 1, GRADIENT_FILL_RECT_V);
}

static void gradient_round_rect(HDC dc, RECT r, int radius, COLORREF top, COLORREF bottom)
{
    int saved = SaveDC(dc);
    BeginPath(dc);
    HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    HPEN pen = CreatePen(PS_SOLID, 1, top);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius * 2, radius * 2);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
    EndPath(dc);
    SelectClipPath(dc, RGN_AND);

    TRIVERTEX vert[2];
    vert[0].x = r.left;
    vert[0].y = r.top;
    vert[0].Red = (COLOR16)(GetRValue(top) << 8);
    vert[0].Green = (COLOR16)(GetGValue(top) << 8);
    vert[0].Blue = (COLOR16)(GetBValue(top) << 8);
    vert[0].Alpha = 0;
    vert[1].x = r.right;
    vert[1].y = r.bottom;
    vert[1].Red = (COLOR16)(GetRValue(bottom) << 8);
    vert[1].Green = (COLOR16)(GetGValue(bottom) << 8);
    vert[1].Blue = (COLOR16)(GetBValue(bottom) << 8);
    vert[1].Alpha = 0;
    GRADIENT_RECT gr = { 0, 1 };
    GradientFill(dc, vert, 2, &gr, 1, GRADIENT_FILL_RECT_V);
    RestoreDC(dc, saved);
}

static void draw_female_symbol(HDC dc, int cx, int cy, int radius, COLORREF color, int width)
{
    HPEN pen = CreatePen(PS_SOLID, width, color);
    HGDIOBJ old = SelectObject(dc, pen);
    HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, cx - radius, cy - radius - radius / 4, cx + radius, cy + radius - radius / 4);
    int bottom = cy + radius - radius / 4;
    MoveToEx(dc, cx, bottom, NULL);
    LineTo(dc, cx, bottom + radius + radius / 3);
    MoveToEx(dc, cx - radius / 2, bottom + radius - radius / 6, NULL);
    LineTo(dc, cx + radius / 2, bottom + radius - radius / 6);
    SelectObject(dc, old_brush);
    SelectObject(dc, old);
    DeleteObject(pen);
}

static void draw_plus(HDC dc, int cx, int cy, int size, COLORREF color, int thickness)
{
    draw_line(dc, cx - size, cy, cx + size, cy, color, thickness);
    draw_line(dc, cx, cy - size, cx, cy + size, color, thickness);
}

static void draw_chevron(HDC dc, int cx, int cy, int size, bool left, COLORREF color)
{
    int d = left ? -1 : 1;
    draw_line(dc, cx - d * size / 2, cy - size, cx + d * size / 2, cy, color, 2);
    draw_line(dc, cx + d * size / 2, cy, cx - d * size / 2, cy + size, color, 2);
}

static void draw_check(HDC dc, int cx, int cy, COLORREF color)
{
    draw_line(dc, cx - 5, cy, cx - 1, cy + 4, color, 2);
    draw_line(dc, cx - 1, cy + 4, cx + 7, cy - 5, color, 2);
}

static void draw_pill_icon(HDC dc, RECT r, COLORREF outline, COLORREF fill)
{
    int radius = rect_h(r) / 2;
    fill_round(dc, r, radius, fill);
    stroke_round(dc, r, radius, outline, 1);
    int mid = r.left + rect_w(r) / 2;
    draw_line(dc, mid, r.top + 1, mid, r.bottom - 1, outline, 1);
    draw_line(dc, r.left + radius / 2, r.top + radius / 2,
              r.left + radius, r.top + radius / 2, mix_color(outline, fill, 35), 2);
}

static void draw_nav_icon(HDC dc, int kind, RECT r, COLORREF color)
{
    int w = rect_w(r);
    int h = rect_h(r);
    int x = r.left;
    int y = r.top;
    if (kind == 0) {
        int s = w / 2 - 2;
        fill_round(dc, RECT_MAKE(x, y, x + s, y + s), 3, color);
        fill_round(dc, RECT_MAKE(x + s + 3, y, x + w, y + s), 3, color);
        fill_round(dc, RECT_MAKE(x, y + s + 3, x + s, y + h), 3, color);
        fill_round(dc, RECT_MAKE(x + s + 3, y + s + 3, x + w, y + h), 3, color);
    } else if (kind == 1) {
        draw_line(dc, x, y + 3, x + w - 4, y + 3, color, 2);
        draw_line(dc, x, y + h - 3, x + w - 4, y + h - 3, color, 2);
        draw_line(dc, x + 6, y + h / 2, x + w, y + h / 2, color, 2);
        fill_round(dc, RECT_MAKE(x, y + 1, x + 3, y + 5), 2, color);
        fill_round(dc, RECT_MAKE(x, y + h - 5, x + 3, y + h - 1), 2, color);
        fill_round(dc, RECT_MAKE(x + 4, y + h / 2 - 2, x + 7, y + h / 2 + 2), 2, color);
    } else if (kind == 2) {
        int base = y + h - 2;
        fill_round(dc, RECT_MAKE(x + 1, base - 8, x + 6, base), 2, color);
        fill_round(dc, RECT_MAKE(x + 9, base - 15, x + 14, base), 2, color);
        fill_round(dc, RECT_MAKE(x + 17, base - 5, x + 22, base), 2, color);
        draw_line(dc, x + 1, base - 10, x + 9, base - 16, color, 2);
        draw_line(dc, x + 9, base - 16, x + 21, base - 8, color, 2);
    } else {
        for (int i = 0; i < 3; ++i) {
            int yy = y + 3 + i * 7;
            draw_line(dc, x, yy, x + w, yy, color, 2);
            int kx = x + (i == 0 ? w / 4 : (i == 1 ? w * 3 / 4 : w / 2));
            fill_round(dc, RECT_MAKE(kx - 2, yy - 3, kx + 3, yy + 3), 3, color);
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Fonts and theme                                                           */
/* ------------------------------------------------------------------------- */

static HFONT make_font(UINT dpi, int px, int weight)
{
    return CreateFontW(-MulDiv(px, (int)dpi, 96), 0, 0, 0, weight, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                       L"Microsoft YaHei UI");
}

void ui_destroy_fonts(App *app)
{
    HFONT *fonts[] = { &app->fH1, &app->fH2, &app->fH3, &app->fBody, &app->fSmall,
                       &app->fTiny, &app->fDisplay, &app->fStat, &app->fBtn,
                       &app->fEdit, &app->fLogo };
    for (size_t i = 0; i < sizeof(fonts) / sizeof(fonts[0]); ++i) {
        if (*fonts[i]) {
            DeleteObject(*fonts[i]);
            *fonts[i] = NULL;
        }
    }
}

void ui_create_fonts(App *app)
{
    UINT dpi = app->dpi ? app->dpi : 96;
    app->fH1 = make_font(dpi, 26, FW_SEMIBOLD);
    app->fH2 = make_font(dpi, 18, FW_SEMIBOLD);
    app->fH3 = make_font(dpi, 15, FW_SEMIBOLD);
    app->fBody = make_font(dpi, 14, FW_NORMAL);
    app->fSmall = make_font(dpi, 12, FW_NORMAL);
    app->fTiny = make_font(dpi, 10, FW_NORMAL);
    app->fDisplay = make_font(dpi, 42, FW_SEMIBOLD);
    app->fStat = make_font(dpi, 27, FW_SEMIBOLD);
    app->fBtn = make_font(dpi, 14, FW_SEMIBOLD);
    app->fEdit = make_font(dpi, 15, FW_NORMAL);
    app->fLogo = make_font(dpi, 17, FW_SEMIBOLD);
}

static void rebuild_brushes(App *app)
{
    if (app->brField) DeleteObject(app->brField);
    if (app->brAccentSoft) DeleteObject(app->brAccentSoft);
    if (app->brCard) DeleteObject(app->brCard);
    if (app->brSidebar) DeleteObject(app->brSidebar);
    app->brField = CreateSolidBrush(app->theme.field);
    app->brAccentSoft = CreateSolidBrush(app->theme.accentSoft);
    app->brCard = CreateSolidBrush(app->theme.card);
    app->brSidebar = CreateSolidBrush(app->theme.sidebar);
}

void ui_apply_theme(App *app)
{
    bool dark = app->theme.dark;
    Theme *t = &app->theme;
    if (dark) {
        t->bg = RGB(17, 20, 25);
        t->bgTop = RGB(25, 21, 31);
        t->bgBottom = RGB(13, 30, 33);
        t->sidebar = RGB(18, 20, 27);
        t->card = RGB(30, 34, 43);
        t->cardAlt = RGB(39, 45, 55);
        t->field = RGB(23, 27, 34);
        t->border = RGB(52, 70, 78);
        t->borderStrong = RGB(76, 107, 115);
        t->text = RGB(242, 247, 247);
        t->textSoft = RGB(207, 225, 226);
        t->textMuted = RGB(148, 166, 172);
        t->textFaint = RGB(103, 119, 125);
        t->accent = RGB(94, 216, 207);
        t->accentHover = RGB(127, 232, 223);
        t->accentSoft = RGB(49, 40, 54);
        t->accentDeep = RGB(233, 122, 168);
        t->lavender = RGB(240, 139, 180);
        t->success = RGB(126, 221, 180);
        t->warning = RGB(242, 196, 109);
        t->danger = RGB(255, 138, 154);
        t->dangerSoft = RGB(58, 36, 48);
        t->grid = RGB(42, 51, 61);
        t->chartDim = RGB(74, 59, 76);
        t->navSel = RGB(50, 42, 57);
        t->overlay = RGB(0, 0, 0);
        t->todayTop = RGB(142, 59, 96);
        t->todayBottom = RGB(31, 111, 106);
        t->onAccent = RGB(245, 255, 255);
        t->onAccentMuted = RGB(203, 235, 233);
        t->onButton = RGB(20, 62, 58);
    } else {
        t->bg = RGB(255, 244, 249);
        t->bgTop = RGB(255, 238, 245);
        t->bgBottom = RGB(224, 247, 250);
        t->sidebar = RGB(255, 250, 253);
        t->card = RGB(255, 255, 255);
        t->cardAlt = RGB(255, 247, 250);
        t->field = RGB(255, 255, 255);
        t->border = RGB(196, 238, 241);
        t->borderStrong = RGB(128, 222, 234);
        t->text = RGB(52, 62, 69);
        t->textSoft = RGB(85, 92, 99);
        t->textMuted = RGB(122, 138, 144);
        t->textFaint = RGB(164, 180, 184);
        t->accent = RGB(31, 142, 135);
        t->accentHover = RGB(47, 168, 160);
        t->accentSoft = RGB(255, 238, 245);
        t->accentDeep = RGB(233, 106, 156);
        t->lavender = RGB(244, 143, 177);
        t->success = RGB(47, 158, 122);
        t->warning = RGB(217, 154, 61);
        t->danger = RGB(228, 92, 116);
        t->dangerSoft = RGB(255, 232, 237);
        t->grid = RGB(230, 247, 248);
        t->chartDim = RGB(255, 214, 228);
        t->navSel = RGB(255, 238, 245);
        t->overlay = RGB(42, 38, 48);
        t->todayTop = RGB(255, 182, 210);
        t->todayBottom = RGB(143, 227, 221);
        t->onAccent = RGB(31, 69, 68);
        t->onAccentMuted = RGB(74, 111, 109);
        t->onButton = RGB(23, 59, 58);
    }
    t->dark = dark;
    rebuild_brushes(app);
    if (app->hwnd) {
        DWORD value = dark ? 1u : 0u;
        if (FAILED(DwmSetWindowAttribute(app->hwnd, 20, &value, sizeof(value)))) {
            DwmSetWindowAttribute(app->hwnd, 19, &value, sizeof(value));
        }
        SetWindowPos(app->hwnd, NULL, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        RedrawWindow(app->hwnd, NULL, NULL,
                     RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
    }
}

void ui_set_theme(App *app, bool dark)
{
    if (app->theme.dark == dark) {
        return;
    }
    WINDOWPLACEMENT wp;
    ZeroMemory(&wp, sizeof(wp));
    wp.length = sizeof(wp);
    bool visible = app->hwnd && IsWindowVisible(app->hwnd);
    if (visible) {
        GetWindowPlacement(app->hwnd, &wp);
        ShowWindow(app->hwnd, SW_HIDE);
    }
    app->theme.dark = dark;
    ui_apply_theme(app);
    if (visible) {
        ShowWindow(app->hwnd, wp.showCmd == SW_SHOWMAXIMIZED ? SW_SHOWMAXIMIZED : SW_SHOW);
        SetForegroundWindow(app->hwnd);
    }
    settings_save(app);
}

void ui_toggle_theme(App *app)
{
    ui_set_theme(app, !app->theme.dark);
}

void ui_init(App *app)
{
    (void)app;
}

void ui_destroy(App *app)
{
    ui_destroy_fonts(app);
    if (app->brField) DeleteObject(app->brField);
    if (app->brAccentSoft) DeleteObject(app->brAccentSoft);
    if (app->brCard) DeleteObject(app->brCard);
    if (app->brSidebar) DeleteObject(app->brSidebar);
    app->brField = NULL;
    app->brAccentSoft = NULL;
    app->brCard = NULL;
    app->brSidebar = NULL;
}

/* ------------------------------------------------------------------------- */
/* Layout                                                                    */
/* ------------------------------------------------------------------------- */

static int filtered_record_count(const App *app)
{
    if (app->filter == FILTER_ALL) {
        return app->entryCount;
    }
    int count = 0;
    for (int i = 0; i < app->entryCount; ++i) {
        const DoseEntry *e = &app->entries[i];
        if (e->year == app->filterYear && e->month == app->filterMonth) {
            ++count;
        }
    }
    return count;
}

static void layout_sidebar(App *app, UiLayout *L, int sidebarW)
{
    int x = ui_scale(app, 16);
    int y = ui_scale(app, 132);
    int h = ui_scale(app, 44);
    int gap = ui_scale(app, 5);
    for (int i = 0; i < VIEW_COUNT; ++i) {
        L->nav[i] = RECT_MAKE(x, y + i * (h + gap), sidebarW - x, y + i * (h + gap) + h);
    }
}

static void layout_dashboard(App *app, UiLayout *L, int scroll)
{
    int cx = L->content.left;
    int cw = L->content.right - L->content.left;
    int top = L->content.top;
    int gap = ui_scale(app, 14);
    int statsH = ui_scale(app, 112);
    int unitW = (cw - gap * 4) / 5;

    L->statCards[0] = RECT_MAKE(cx, top, cx + unitW * 2 + gap, top + statsH);
    for (int i = 1; i < 4; ++i) {
        int x = cx + unitW * (i + 1) + gap * i;
        L->statCards[i] = RECT_MAKE(x, top, x + unitW, top + statsH);
    }

    int bottomY = top + statsH + ui_scale(app, 16);
    int bottomH = L->content.bottom - bottomY;
    if (bottomH < ui_scale(app, 300)) {
        bottomH = ui_scale(app, 300);
    }
    int chartW = (cw - ui_scale(app, 16)) * 63 / 100;
    L->chartCard = RECT_MAKE(cx, bottomY, cx + chartW, bottomY + bottomH);
    L->recentCard = RECT_MAKE(cx + chartW + ui_scale(app, 16), bottomY,
                              cx + cw, bottomY + bottomH);

    L->recentAll = RECT_MAKE(L->recentCard.right - ui_scale(app, 94),
                             L->recentCard.top + ui_scale(app, 18),
                             L->recentCard.right - ui_scale(app, 20),
                             L->recentCard.top + ui_scale(app, 42));

    int rowH = ui_scale(app, 58);
    int rowGap = ui_scale(app, 2);
    int available = bottomH - ui_scale(app, 68);
    int rows = available / (rowH + rowGap);
    if (rows < 0) rows = 0;
    if (rows > 8) rows = 8;
    int maxRows = app->entryCount;
    if (rows > maxRows) rows = maxRows;
    L->recentCount = rows;
    for (int i = 0; i < rows; ++i) {
        int y = L->recentCard.top + ui_scale(app, 58) + i * (rowH + rowGap);
        L->recentRows[i] = RECT_MAKE(L->recentCard.left + ui_scale(app, 12), y,
                                     L->recentCard.right - ui_scale(app, 12), y + rowH);
        L->recentIds[i] = app->entries[i].id;
    }
    L->contentHeight = app->height;

    if (scroll > 0) {
        for (int i = 0; i < 4; ++i) L->statCards[i] = rect_offset(L->statCards[i], 0, -scroll);
        L->chartCard = rect_offset(L->chartCard, 0, -scroll);
        L->recentCard = rect_offset(L->recentCard, 0, -scroll);
        L->recentAll = rect_offset(L->recentAll, 0, -scroll);
        for (int i = 0; i < L->recentCount; ++i) {
            L->recentRows[i] = rect_offset(L->recentRows[i], 0, -scroll);
        }
    }
}

static void layout_records(App *app, UiLayout *L)
{
    int cx = L->content.left;
    int top = L->content.top;
    int btn = ui_scale(app, 34);

    L->filterPrev = RECT_MAKE(cx, top + ui_scale(app, 2), cx + btn, top + btn + ui_scale(app, 2));
    L->filterNext = RECT_MAKE(cx + ui_scale(app, 190), top + ui_scale(app, 2),
                              cx + ui_scale(app, 190) + btn, top + btn + ui_scale(app, 2));
    L->filterToday = RECT_MAKE(L->filterNext.right + ui_scale(app, 10),
                               L->filterPrev.top, L->filterNext.right + ui_scale(app, 94),
                               L->filterPrev.bottom);
    L->filterMode = RECT_MAKE(L->content.right - ui_scale(app, 104), L->filterPrev.top,
                              L->content.right, L->filterPrev.bottom);

    int rowH = ui_scale(app, 74);
    int gap = ui_scale(app, 8);
    L->recordList = RECT_MAKE(cx, top + ui_scale(app, 52), L->content.right,
                              L->content.bottom);

    int total = filtered_record_count(app);
    int contentH = total > 0 ? total * rowH + (total - 1) * gap : 0;
    int listH = L->recordList.bottom - L->recordList.top;
    app->recordScrollMax = contentH > listH ? contentH - listH : 0;
    if (app->recordScroll < 0) app->recordScroll = 0;
    if (app->recordScroll > app->recordScrollMax) app->recordScroll = app->recordScrollMax;

    int startIndex = 0;
    if (app->recordScroll > 0 && total > 0) {
        startIndex = app->recordScroll / (rowH + gap);
    }
    int visible = 0;
    int rowIndex = 0;
    for (int i = 0; i < app->entryCount && visible < 24; ++i) {
        const DoseEntry *e = &app->entries[i];
        if (app->filter == FILTER_MONTH &&
            (e->year != app->filterYear || e->month != app->filterMonth)) {
            continue;
        }
        if (rowIndex++ < startIndex) {
            continue;
        }
        int y = L->recordList.top + (rowIndex - 1) * (rowH + gap) - app->recordScroll;
        if (y + rowH < L->recordList.top) {
            continue;
        }
        if (y > L->recordList.bottom) {
            break;
        }
        L->recordRows[visible] = RECT_MAKE(cx, y, L->content.right - ui_scale(app, 12), y + rowH);
        L->recordIds[visible] = e->id;
        ++visible;
    }
    L->recordCount = visible;

    if (app->recordScrollMax > 0) {
        int trackX = L->content.right - ui_scale(app, 5);
        L->recordScrollTrack = RECT_MAKE(trackX, L->recordList.top,
                                         trackX + ui_scale(app, 4), L->recordList.bottom);
        int trackH = rect_h(L->recordScrollTrack);
        int thumbH = trackH * listH / contentH;
        if (thumbH < ui_scale(app, 36)) thumbH = ui_scale(app, 36);
        int travel = trackH - thumbH;
        int thumbY = L->recordScrollTrack.top;
        if (app->recordScrollMax > 0) {
            thumbY += travel * app->recordScroll / app->recordScrollMax;
        }
        L->recordScrollThumb = RECT_MAKE(L->recordScrollTrack.left, thumbY,
                                         L->recordScrollTrack.right, thumbY + thumbH);
    } else {
        SetRectEmpty(&L->recordScrollTrack);
        SetRectEmpty(&L->recordScrollThumb);
    }
    L->contentHeight = app->height;
}

static void layout_trends(App *app, UiLayout *L, int scroll)
{
    int cx = L->content.left;
    int cw = L->content.right - L->content.left;
    int top = L->content.top;
    int gap = ui_scale(app, 14);
    int statsH = ui_scale(app, 100);
    int unitW = (cw - gap * 3) / 4;
    for (int i = 0; i < 4; ++i) {
        int x = cx + i * (unitW + gap);
        L->statCards[i] = RECT_MAKE(x, top, x + unitW, top + statsH);
    }
    int chartY = top + statsH + ui_scale(app, 16);
    int chartH = ui_scale(app, 285);
    L->trendChartCard = RECT_MAKE(cx, chartY, L->content.right, chartY + chartH);
    int bottomY = chartY + chartH + ui_scale(app, 16);
    int bottomH = ui_scale(app, 250);
    int heatW = (cw - ui_scale(app, 16)) * 47 / 100;
    L->heatmapCard = RECT_MAKE(cx, bottomY, cx + heatW, bottomY + bottomH);
    L->medsCard = RECT_MAKE(cx + heatW + ui_scale(app, 16), bottomY,
                            L->content.right, bottomY + bottomH);
    L->contentHeight = bottomY + bottomH + ui_scale(app, 26);

    if (scroll > 0) {
        for (int i = 0; i < 4; ++i) L->statCards[i] = rect_offset(L->statCards[i], 0, -scroll);
        L->trendChartCard = rect_offset(L->trendChartCard, 0, -scroll);
        L->heatmapCard = rect_offset(L->heatmapCard, 0, -scroll);
        L->medsCard = rect_offset(L->medsCard, 0, -scroll);
    }
}

static void layout_settings(App *app, UiLayout *L, int scroll)
{
    int cx = L->content.left;
    int cw = L->content.right - L->content.left;
    int top = L->content.top;
    int gap = ui_scale(app, 14);

    L->appearanceCard = RECT_MAKE(cx, top, cx + cw, top + ui_scale(app, 92));
    L->themeToggle = RECT_MAKE(L->appearanceCard.right - ui_scale(app, 76),
                               L->appearanceCard.top + ui_scale(app, 30),
                               L->appearanceCard.right - ui_scale(app, 24),
                               L->appearanceCard.top + ui_scale(app, 62));

    int dataY = L->appearanceCard.bottom + gap;
    L->dataCard = RECT_MAKE(cx, dataY, cx + cw, dataY + ui_scale(app, 238));
    L->exportBtn = RECT_MAKE(L->dataCard.left + ui_scale(app, 22),
                             L->dataCard.bottom - ui_scale(app, 66),
                             L->dataCard.left + ui_scale(app, 142),
                             L->dataCard.bottom - ui_scale(app, 24));
    L->folderBtn = RECT_MAKE(L->exportBtn.right + ui_scale(app, 10), L->exportBtn.top,
                             L->exportBtn.right + ui_scale(app, 130), L->exportBtn.bottom);
    L->clearBtn = RECT_MAKE(L->folderBtn.right + ui_scale(app, 10), L->exportBtn.top,
                            L->folderBtn.right + ui_scale(app, 240), L->exportBtn.bottom);

    int aboutY = L->dataCard.bottom + gap;
    L->aboutCard = RECT_MAKE(cx, aboutY, cx + cw, aboutY + ui_scale(app, 174));
    L->contentHeight = L->aboutCard.bottom + ui_scale(app, 26);

    if (scroll > 0) {
        L->appearanceCard = rect_offset(L->appearanceCard, 0, -scroll);
        L->themeToggle = rect_offset(L->themeToggle, 0, -scroll);
        L->dataCard = rect_offset(L->dataCard, 0, -scroll);
        L->exportBtn = rect_offset(L->exportBtn, 0, -scroll);
        L->folderBtn = rect_offset(L->folderBtn, 0, -scroll);
        L->clearBtn = rect_offset(L->clearBtn, 0, -scroll);
        L->aboutCard = rect_offset(L->aboutCard, 0, -scroll);
    }
}

static void layout_editor(App *app, UiLayout *L)
{
    int pw = ui_scale(app, 620);
    int ph = ui_scale(app, 552);
    if (pw > app->width - ui_scale(app, 24)) pw = app->width - ui_scale(app, 24);
    if (ph > app->height - ui_scale(app, 24)) ph = app->height - ui_scale(app, 24);
    L->panel = RECT_MAKE((app->width - pw) / 2, (app->height - ph) / 2,
                         (app->width - pw) / 2 + pw, (app->height - ph) / 2 + ph);

    int left = L->panel.left + ui_scale(app, 34);
    int right = L->panel.right - ui_scale(app, 34);
    L->modalTitle = RECT_MAKE(left, L->panel.top + ui_scale(app, 24), right,
                              L->panel.top + ui_scale(app, 54));
    L->modalSubtitle = RECT_MAKE(left, L->panel.top + ui_scale(app, 58), right,
                                 L->panel.top + ui_scale(app, 78));
    L->modalClose = RECT_MAKE(L->panel.right - ui_scale(app, 50), L->panel.top + ui_scale(app, 24),
                              L->panel.right - ui_scale(app, 22), L->panel.top + ui_scale(app, 52));
    int closeCx = (L->modalClose.left + L->modalClose.right) / 2;
    int closeCy = (L->modalClose.top + L->modalClose.bottom) / 2;
    L->modalClose = RECT_MAKE(closeCx - ui_scale(app, 16), closeCy - ui_scale(app, 16),
                              closeCx + ui_scale(app, 16), closeCy + ui_scale(app, 16));

    int fieldH = ui_scale(app, 44);
    int formTop = L->panel.top + ui_scale(app, 104);
    int qw = ui_scale(app, 62);
    L->fDate = RECT_MAKE(left, formTop, left + ui_scale(app, 214), formTop + fieldH);
    L->quickToday = RECT_MAKE(L->fDate.right + ui_scale(app, 8), formTop,
                              L->fDate.right + ui_scale(app, 8) + qw, formTop + fieldH);
    L->quickYesterday = RECT_MAKE(L->quickToday.right + ui_scale(app, 8), formTop,
                                  L->quickToday.right + ui_scale(app, 8) + qw, formTop + fieldH);
    L->fTime = RECT_MAKE(left + ui_scale(app, 382), formTop, right,
                         formTop + fieldH);

    int row2 = formTop + ui_scale(app, 76);
    L->bPreset = RECT_MAKE(right - ui_scale(app, 104), row2, right, row2 + fieldH);
    L->fMed = RECT_MAKE(left, row2, L->bPreset.left - ui_scale(app, 8), row2 + fieldH);

    int row3 = row2 + ui_scale(app, 76);
    L->fDose = RECT_MAKE(left, row3, left + ui_scale(app, 170), row3 + fieldH);
    L->bUnit = RECT_MAKE(L->fDose.right + ui_scale(app, 8), row3,
                         L->fDose.right + ui_scale(app, 118), row3 + fieldH);
    L->bRoute = RECT_MAKE(left + ui_scale(app, 312), row3, right, row3 + fieldH);

    int row4 = row3 + ui_scale(app, 76);
    L->fNote = RECT_MAKE(left, row4, right, row4 + ui_scale(app, 48));
    L->errorRect = RECT_MAKE(left, L->fNote.bottom + ui_scale(app, 7), right,
                             L->fNote.bottom + ui_scale(app, 29));

    int footerY = L->panel.bottom - ui_scale(app, 64);
    L->modalSave = RECT_MAKE(right - ui_scale(app, 126), footerY + ui_scale(app, 10),
                             right, footerY + ui_scale(app, 52));
    L->modalCancel = RECT_MAKE(L->modalSave.left - ui_scale(app, 106), L->modalSave.top,
                               L->modalSave.left - ui_scale(app, 10), L->modalSave.bottom);
    L->modalDelete = RECT_MAKE(left, L->modalSave.top, left + ui_scale(app, 150),
                               L->modalSave.bottom);
}

static void layout_confirm(App *app, UiLayout *L)
{
    int pw = ui_scale(app, 420);
    int ph = ui_scale(app, 222);
    L->confirmPanel = RECT_MAKE((app->width - pw) / 2, (app->height - ph) / 2,
                                (app->width - pw) / 2 + pw, (app->height - ph) / 2 + ph);
    int right = L->confirmPanel.right - ui_scale(app, 24);
    int bottom = L->confirmPanel.bottom - ui_scale(app, 22);
    L->confirmYes = RECT_MAKE(right - ui_scale(app, 100), bottom - ui_scale(app, 42),
                              right, bottom);
    L->confirmNo = RECT_MAKE(L->confirmYes.left - ui_scale(app, 106), L->confirmYes.top,
                             L->confirmYes.left - ui_scale(app, 10), L->confirmYes.bottom);
}

static void layout_view(App *app, UiLayout *L, int scroll)
{
    ZeroMemory(&L->statCards, sizeof(L->statCards));
    ZeroMemory(&L->recentRows, sizeof(L->recentRows));
    L->recentCount = 0;
    L->recordCount = 0;
    L->hasViewScroll = false;
    SetRectEmpty(&L->viewScrollTrack);
    SetRectEmpty(&L->viewScrollThumb);

    switch (app->view) {
    case VIEW_DASHBOARD:
        layout_dashboard(app, L, scroll);
        break;
    case VIEW_RECORDS:
        layout_records(app, L);
        break;
    case VIEW_TRENDS:
        layout_trends(app, L, scroll);
        break;
    case VIEW_SETTINGS:
        layout_settings(app, L, scroll);
        break;
    default:
        break;
    }
}

void ui_layout(App *app)
{
    if (app->width <= 0 || app->height <= 0) {
        return;
    }
    UiLayout *L = &app->layout;
    ZeroMemory(L, sizeof(*L));

    int sidebarW = app->width < ui_scale(app, 1160) ? ui_scale(app, 210) : ui_scale(app, 226);
    int pad = app->width < ui_scale(app, 1160) ? ui_scale(app, 24) : ui_scale(app, 32);
    int cx = sidebarW + pad;
    int cw = app->width - cx - pad;
    if (cw < ui_scale(app, 500)) {
        cw = app->width - cx - ui_scale(app, 12);
    }
    L->content = RECT_MAKE(cx, ui_scale(app, 108), cx + cw, app->height - ui_scale(app, 26));
    L->addBtn = RECT_MAKE(L->content.right - ui_scale(app, 146), ui_scale(app, 30),
                          L->content.right, ui_scale(app, 74));
    layout_sidebar(app, L, sidebarW);

    layout_view(app, L, 0);
    app->viewScrollMax = L->contentHeight > app->height ? L->contentHeight - app->height : 0;
    if (app->viewScroll < 0) app->viewScroll = 0;
    if (app->viewScroll > app->viewScrollMax) app->viewScroll = app->viewScrollMax;
    if (app->viewScroll > 0) {
        layout_view(app, L, app->viewScroll);
    }
    L->hasViewScroll = app->viewScrollMax > 0;
    if (L->hasViewScroll) {
        int x = app->width - ui_scale(app, 16);
        L->viewScrollTrack = RECT_MAKE(x, L->content.top, x + ui_scale(app, 5),
                                       L->content.bottom);
        int trackH = rect_h(L->viewScrollTrack);
        int thumbH = trackH * app->height / (app->height + app->viewScrollMax);
        if (thumbH < ui_scale(app, 40)) thumbH = ui_scale(app, 40);
        int travel = trackH - thumbH;
        int y = L->viewScrollTrack.top;
        if (app->viewScrollMax > 0) {
            y += travel * app->viewScroll / app->viewScrollMax;
        }
        L->viewScrollThumb = RECT_MAKE(L->viewScrollTrack.left, y,
                                       L->viewScrollTrack.right, y + thumbH);
    }

    if (app->editorOpen) {
        layout_editor(app, L);
    }
    if (app->confirm != CONFIRM_NONE) {
        layout_confirm(app, L);
    }
}


/* ------------------------------------------------------------------------- */
/* Buttons and small painted components                                      */
/* ------------------------------------------------------------------------- */

static void draw_primary_button(App *app, HDC dc, RECT r, const wchar_t *label, bool hover, bool plus)
{
    int radius = ui_scale(app, 14);
    COLORREF top = hover ? mix_color(app->theme.accentHover, RGB(255, 255, 255), 12)
                         : app->theme.accentHover;
    COLORREF bottom = hover ? mix_color(app->theme.lavender, RGB(255, 255, 255), 12)
                            : app->theme.lavender;
    gradient_round_rect(dc, r, radius, top, bottom);
    stroke_round(dc, r, radius, mix_color(app->theme.borderStrong, app->theme.accentDeep, 25), 1);
    int iconW = plus ? ui_scale(app, 18) : 0;
    int tw = text_width(dc, app->fBtn, label);
    int total = tw + iconW + (plus ? ui_scale(app, 7) : 0);
    int startX = (r.left + r.right - total) / 2;
    int cy = (r.top + r.bottom) / 2;
    if (plus) {
        draw_plus(dc, startX + ui_scale(app, 6), cy, ui_scale(app, 6), app->theme.onButton, 2);
        startX += iconW + ui_scale(app, 7);
    }
    RECT tr = RECT_MAKE(startX, r.top, startX + tw + 2, r.bottom);
    draw_text(dc, label, tr, app->fBtn, app->theme.onButton,
              DT_SINGLELINE | DT_VCENTER | DT_LEFT);
}

static void draw_soft_button(App *app, HDC dc, RECT r, const wchar_t *label, bool hover)
{
    COLORREF bg = hover ? mix_color(app->theme.accentSoft, app->theme.accent, 12) : app->theme.accentSoft;
    fill_round(dc, r, ui_scale(app, 10), bg);
    draw_text_center(dc, label, r, app->fBtn, app->theme.accent);
}

static void draw_outline_button(App *app, HDC dc, RECT r, const wchar_t *label, bool hover)
{
    COLORREF bg = hover ? app->theme.cardAlt : app->theme.field;
    fill_round(dc, r, ui_scale(app, 10), bg);
    stroke_round(dc, r, ui_scale(app, 10), app->theme.borderStrong, 1);
    draw_text_center(dc, label, r, app->fBtn, app->theme.textSoft);
}

static void draw_danger_button(App *app, HDC dc, RECT r, const wchar_t *label, bool hover)
{
    COLORREF bg = hover ? mix_color(app->theme.dangerSoft, app->theme.danger, 12) : app->theme.dangerSoft;
    fill_round(dc, r, ui_scale(app, 10), bg);
    stroke_round(dc, r, ui_scale(app, 10), hover ? app->theme.danger : app->theme.border, 1);
    draw_text_center(dc, label, r, app->fBtn, app->theme.danger);
}

static void draw_round_icon_button(App *app, HDC dc, RECT r, int kind, bool hover)
{
    COLORREF bg = hover ? app->theme.cardAlt : app->theme.field;
    fill_round(dc, r, rect_h(r) / 2, bg);
    stroke_round(dc, r, rect_h(r) / 2, app->theme.border, 1);
    int cx = (r.left + r.right) / 2;
    int cy = (r.top + r.bottom) / 2;
    if (kind == 0) {
        draw_chevron(dc, cx, cy, ui_scale(app, 5), true, app->theme.textSoft);
    } else if (kind == 1) {
        draw_chevron(dc, cx, cy, ui_scale(app, 5), false, app->theme.textSoft);
    } else if (kind == 3) {
        draw_female_symbol(dc, cx, cy, ui_scale(app, 5), app->theme.accent, 2);
    }
}

static void draw_close_x(App *app, HDC dc, RECT r, bool hover)
{
    if (hover) {
        fill_round(dc, r, rect_h(r) / 2, app->theme.cardAlt);
    }
    int cx = (r.left + r.right) / 2;
    int cy = (r.top + r.bottom) / 2;
    int s = ui_scale(app, 5);
    draw_line(dc, cx - s, cy - s, cx + s, cy + s, app->theme.textMuted, 2);
    draw_line(dc, cx + s, cy - s, cx - s, cy + s, app->theme.textMuted, 2);
}

static void draw_input_box(App *app, HDC dc, RECT r, bool focused)
{
    COLORREF bg = app->theme.field;
    COLORREF border = focused ? app->theme.accent : app->theme.border;
    fill_round(dc, r, ui_scale(app, 10), bg);
    stroke_round(dc, r, ui_scale(app, 10), border, focused ? 2 : 1);
}

static void draw_tag(App *app, HDC dc, RECT r, const wchar_t *text, COLORREF fg, COLORREF bg)
{
    fill_round(dc, r, rect_h(r) / 2, bg);
    draw_text_center(dc, text, r, app->fTiny, fg);
}

static void draw_field_label(App *app, HDC dc, RECT field, const wchar_t *label)
{
    RECT lr = RECT_MAKE(field.left + ui_scale(app, 2), field.top - ui_scale(app, 21),
                        field.right, field.top - ui_scale(app, 4));
    draw_text(dc, label, lr, app->fTiny, app->theme.textMuted,
              DT_SINGLELINE | DT_VCENTER | DT_LEFT);
}

/* ------------------------------------------------------------------------- */
/* Sidebar and header                                                        */
/* ------------------------------------------------------------------------- */

static void paint_sidebar(App *app, HDC dc)
{
    Theme *t = &app->theme;
    int sidebarW = app->width < ui_scale(app, 1160) ? ui_scale(app, 210) : ui_scale(app, 226);
    fill_rect(dc, RECT_MAKE(0, 0, sidebarW, app->height), t->sidebar);
    draw_line(dc, sidebarW - 1, 0, sidebarW - 1, app->height, t->border, 1);

    RECT logo = RECT_MAKE(ui_scale(app, 24), ui_scale(app, 28),
                          ui_scale(app, 64), ui_scale(app, 68));
    gradient_round_rect(dc, logo, ui_scale(app, 12), t->accentHover, t->lavender);
    draw_female_symbol(dc, (logo.left + logo.right) / 2, (logo.top + logo.bottom) / 2 + ui_scale(app, 1),
                       ui_scale(app, 8), t->onButton, 2);

    draw_text(dc, L"EstroLog", RECT_MAKE(ui_scale(app, 76), ui_scale(app, 29),
                                         sidebarW - ui_scale(app, 12), ui_scale(app, 49)),
              app->fLogo, t->text, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    draw_text(dc, L"雌激素小窝", RECT_MAKE(ui_scale(app, 76), ui_scale(app, 50),
                                           sidebarW - ui_scale(app, 12), ui_scale(app, 66)),
              app->fTiny, t->textMuted, DT_SINGLELINE | DT_VCENTER | DT_LEFT);

    draw_text(dc, L"小窝导航", RECT_MAKE(ui_scale(app, 24), ui_scale(app, 104),
                                         sidebarW - ui_scale(app, 20), ui_scale(app, 122)),
              app->fTiny, t->textFaint, DT_SINGLELINE | DT_VCENTER | DT_LEFT);

    static const wchar_t *labels[VIEW_COUNT] = {
        L"小窝", L"记录", L"趋势", L"设置"
    };
    for (int i = 0; i < VIEW_COUNT; ++i) {
        RECT r = app->layout.nav[i];
        bool selected = (app->view == i);
        bool hover = (app->hover.kind == HIT_NAV && app->hover.index == i && !selected);
        if (selected) {
            fill_round(dc, r, ui_scale(app, 11), t->navSel);
            fill_round(dc, RECT_MAKE(r.left + ui_scale(app, 1), r.top + ui_scale(app, 12),
                                     r.left + ui_scale(app, 4), r.bottom - ui_scale(app, 12)),
                       ui_scale(app, 2), t->accent);
        } else if (hover) {
            fill_round(dc, r, ui_scale(app, 11), t->cardAlt);
        }
        COLORREF fg = selected ? t->accent : t->textMuted;
        RECT icon = RECT_MAKE(r.left + ui_scale(app, 17), r.top + ui_scale(app, 13),
                              r.left + ui_scale(app, 35), r.top + ui_scale(app, 31));
        draw_nav_icon(dc, i, icon, fg);
        RECT tr = RECT_MAKE(r.left + ui_scale(app, 48), r.top, r.right - ui_scale(app, 12), r.bottom);
        draw_text(dc, labels[i], tr, app->fBtn, fg, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    }

    int footerY = app->height - ui_scale(app, 92);
    draw_line(dc, ui_scale(app, 24), footerY, sidebarW - ui_scale(app, 24), footerY, t->border, 1);
    draw_round_icon_button(app, dc, RECT_MAKE(ui_scale(app, 22), footerY + ui_scale(app, 20),
                                              ui_scale(app, 40), footerY + ui_scale(app, 38)),
                           3, false);
    draw_text(dc, L"只存本地喵", RECT_MAKE(ui_scale(app, 48), footerY + ui_scale(app, 18),
                                            sidebarW - ui_scale(app, 16), footerY + ui_scale(app, 34)),
              app->fTiny, t->textMuted, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    draw_text(dc, L"隐私优先 · 不联网", RECT_MAKE(ui_scale(app, 48), footerY + ui_scale(app, 34),
                                                   sidebarW - ui_scale(app, 16), footerY + ui_scale(app, 50)),
              app->fTiny, t->textFaint, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
}

static void paint_header(App *app, HDC dc)
{
    Theme *t = &app->theme;
    const wchar_t *title = L"小窝概览";
    const wchar_t *subtitle = L"记录每一次，让小爪印有迹可循。";
    wchar_t subBuf[160];
    int y, mo, d;
    date_today(&y, &mo, &d);

    switch (app->view) {
    case VIEW_DASHBOARD: {
        int hour = 0, minute = 0;
        time_now(&hour, &minute);
        const wchar_t *greet = L"你好";
        if (hour < 5) greet = L"夜深了";
        else if (hour < 9) greet = L"早上好";
        else if (hour < 12) greet = L"上午好";
        else if (hour < 14) greet = L"中午好";
        else if (hour < 18) greet = L"下午好";
        else greet = L"晚上好";
        swprintf_s(subBuf, _countof(subBuf), L"%d月%d日 %ls · %ls喵，今天也要照顾好自己。",
                   mo, d, weekday_cn(date_weekday(y, mo, d)), greet);
        subtitle = subBuf;
        title = L"小窝概览";
        break;
    }
    case VIEW_RECORDS:
        title = L"小记录";
        subtitle = L"按时间回看每一笔记录，补记也可以喵。";
        break;
    case VIEW_TRENDS:
        title = L"小趋势";
        subtitle = L"不追求完美，只看看坚持留下的小爪印。";
        break;
    case VIEW_SETTINGS:
        title = L"小窝设置";
        subtitle = L"把小窝调成你喜欢的样子喵。";
        break;
    default:
        break;
    }

    RECT titleR = RECT_MAKE(app->layout.content.left, ui_scale(app, 24),
                            app->layout.content.right - ui_scale(app, 170), ui_scale(app, 58));
    draw_text(dc, title, titleR, app->fH1, t->accent, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    RECT subR = RECT_MAKE(app->layout.content.left, ui_scale(app, 60),
                          app->layout.content.right - ui_scale(app, 160), ui_scale(app, 82));
    draw_text(dc, subtitle, subR, app->fSmall, t->textMuted,
              DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);

    bool hover = app->hover.kind == HIT_ADD;
    draw_primary_button(app, dc, app->layout.addBtn, L"记一笔", hover, true);
}

/* ------------------------------------------------------------------------- */
/* Dashboard                                                                 */
/* ------------------------------------------------------------------------- */

static void paint_metric_card(App *app, HDC dc, RECT r, const wchar_t *label,
                              const wchar_t *value, const wchar_t *suffix,
                              const wchar_t *sub)
{
    Theme *t = &app->theme;
    draw_card(app, dc, r);
    draw_text(dc, label, RECT_MAKE(r.left + ui_scale(app, 18), r.top + ui_scale(app, 13),
                                   r.right - ui_scale(app, 14), r.top + ui_scale(app, 31)),
              app->fSmall, t->textMuted, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    int vw = text_width(dc, app->fStat, value);
    RECT vr = RECT_MAKE(r.left + ui_scale(app, 18), r.top + ui_scale(app, 33),
                        r.left + ui_scale(app, 18) + vw + 4, r.top + ui_scale(app, 68));
    draw_text(dc, value, vr, app->fStat, t->text, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    if (suffix && *suffix) {
        RECT sr = RECT_MAKE(vr.right, r.top + ui_scale(app, 44),
                            r.right - ui_scale(app, 12), r.top + ui_scale(app, 64));
        draw_text(dc, suffix, sr, app->fTiny, t->textMuted, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    }
    draw_text(dc, sub, RECT_MAKE(r.left + ui_scale(app, 18), r.top + ui_scale(app, 76),
                                 r.right - ui_scale(app, 14), r.top + ui_scale(app, 98)),
              app->fTiny, t->textFaint, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);
    fill_round(dc, RECT_MAKE(r.right - ui_scale(app, 26), r.top + ui_scale(app, 18),
                             r.right - ui_scale(app, 22), r.top + ui_scale(app, 22)),
               ui_scale(app, 2), t->accent);
}

static void paint_today_card(App *app, HDC dc, RECT r, const Stats *st)
{
    Theme *t = &app->theme;
    gradient_round_rect(dc, r, ui_scale(app, 18), t->todayTop, t->todayBottom);
    int y, mo, d;
    date_today(&y, &mo, &d);

    draw_text(dc, L"今天", RECT_MAKE(r.left + ui_scale(app, 20), r.top + ui_scale(app, 13),
                                     r.left + ui_scale(app, 120), r.top + ui_scale(app, 33)),
              app->fSmall, t->onAccentMuted, DT_SINGLELINE | DT_VCENTER | DT_LEFT);

    wchar_t date[64];
    swprintf_s(date, _countof(date), L"%d月%d日 · %ls", mo, d, weekday_cn(date_weekday(y, mo, d)));
    draw_text_right(dc, date, RECT_MAKE(r.right - ui_scale(app, 190), r.top + ui_scale(app, 13),
                                        r.right - ui_scale(app, 20), r.top + ui_scale(app, 33)),
                    app->fTiny, t->onAccentMuted);

    wchar_t count[32];
    swprintf_s(count, _countof(count), L"%d", st->todayCount);
    int cw = text_width(dc, app->fDisplay, count);
    draw_text(dc, count, RECT_MAKE(r.left + ui_scale(app, 20), r.top + ui_scale(app, 31),
                                   r.left + ui_scale(app, 20) + cw + 6, r.top + ui_scale(app, 79)),
              app->fDisplay, t->onAccent, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    draw_text(dc, L"次", RECT_MAKE(r.left + ui_scale(app, 26) + cw, r.top + ui_scale(app, 50),
                                   r.left + ui_scale(app, 72) + cw, r.top + ui_scale(app, 72)),
              app->fSmall, t->onAccentMuted, DT_SINGLELINE | DT_VCENTER | DT_LEFT);

    const wchar_t *sub = st->todayCount > 0 ? L"今天的记录已经收好啦喵" : L"还没有记录喵，点右上角记一笔";
    draw_text(dc, sub, RECT_MAKE(r.left + ui_scale(app, 20), r.top + ui_scale(app, 83),
                                 r.right - ui_scale(app, 120), r.top + ui_scale(app, 102)),
              app->fTiny, t->onAccentMuted, DT_SINGLELINE | DT_VCENTER | DT_LEFT);

    int symbolX = r.right - ui_scale(app, 58);
    int symbolY = r.top + ui_scale(app, 56);
    draw_female_symbol(dc, symbolX, symbolY, ui_scale(app, 22), t->onAccentMuted, 2);
}

static int day_count_for_chart(const App *app, int dayIndex)
{
    return entries_on_day(app, dayIndex);
}

static void paint_chart_card(App *app, HDC dc, RECT card, int days,
                             const wchar_t *title, const wchar_t *subtitle)
{
    Theme *t = &app->theme;
    draw_card(app, dc, card);

    draw_text(dc, title, RECT_MAKE(card.left + ui_scale(app, 20), card.top + ui_scale(app, 16),
                                   card.right - ui_scale(app, 150), card.top + ui_scale(app, 38)),
              app->fH2, t->accent, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    draw_text(dc, subtitle, RECT_MAKE(card.left + ui_scale(app, 20), card.top + ui_scale(app, 40),
                                      card.right - ui_scale(app, 150), card.top + ui_scale(app, 58)),
              app->fTiny, t->textMuted, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);

    int ty, tm, td;
    date_today(&ty, &tm, &td);
    int today = date_to_days(ty, tm, td);
    int counts[31];
    int total = 0;
    int maxCount = 0;
    if (days > 31) days = 31;
    for (int i = 0; i < days; ++i) {
        counts[i] = day_count_for_chart(app, today - days + 1 + i);
        total += counts[i];
        if (counts[i] > maxCount) maxCount = counts[i];
    }
    double average = days > 0 ? (double)total / (double)days : 0.0;

    wchar_t avg[64];
    swprintf_s(avg, _countof(avg), L"%d 天日均 %.1f 次", days, average);
    int aw = text_width(dc, app->fTiny, avg) + ui_scale(app, 22);
    RECT pill = RECT_MAKE(card.right - ui_scale(app, 20) - aw, card.top + ui_scale(app, 17),
                          card.right - ui_scale(app, 20), card.top + ui_scale(app, 41));
    fill_round(dc, pill, rect_h(pill) / 2, t->accentSoft);
    draw_text_center(dc, avg, pill, app->fTiny, t->accent);

    RECT plot = RECT_MAKE(card.left + ui_scale(app, 42), card.top + ui_scale(app, 82),
                          card.right - ui_scale(app, 20), card.bottom - ui_scale(app, 46));
    if (rect_h(plot) < ui_scale(app, 80)) {
        plot.top = card.top + ui_scale(app, 70);
    }
    int yMax = maxCount > 3 ? maxCount : 3;
    for (int k = 0; k <= 3; ++k) {
        int value = yMax * k / 3;
        int yy = plot.bottom - (plot.bottom - plot.top) * k / 3;
        draw_line(dc, plot.left, yy, plot.right, yy, k == 0 ? t->borderStrong : t->grid, 1);
        wchar_t label[16];
        swprintf_s(label, _countof(label), L"%d", value);
        draw_text_right(dc, label, RECT_MAKE(plot.left - ui_scale(app, 30), yy - ui_scale(app, 8),
                                             plot.left - ui_scale(app, 6), yy + ui_scale(app, 8)),
                        app->fTiny, t->textFaint);
    }

    int slot = rect_w(plot) / days;
    int barW = slot * 55 / 100;
    if (barW > ui_scale(app, 28)) barW = ui_scale(app, 28);
    if (barW < ui_scale(app, 4)) barW = ui_scale(app, 4);
    int labelStep = days <= 14 ? 2 : 5;
    for (int i = 0; i < days; ++i) {
        int x = plot.left + slot * i + (slot - barW) / 2;
        int h = 0;
        if (yMax > 0) {
            h = (plot.bottom - plot.top) * counts[i] / yMax;
        }
        if (counts[i] > 0) {
            if (h < ui_scale(app, 4)) h = ui_scale(app, 4);
            RECT br = RECT_MAKE(x, plot.bottom - h, x + barW, plot.bottom);
            COLORREF color = (i == days - 1) ? t->accent
                                             : mix_color(t->accent, t->card, 55);
            fill_round(dc, br, ui_scale(app, 4), color);
            if (slot >= ui_scale(app, 28)) {
                wchar_t cv[16];
                swprintf_s(cv, _countof(cv), L"%d", counts[i]);
                draw_text_center(dc, cv, RECT_MAKE(x - ui_scale(app, 8),
                                                   plot.bottom - h - ui_scale(app, 18),
                                                   x + barW + ui_scale(app, 8),
                                                   plot.bottom - h - ui_scale(app, 2)),
                                 app->fTiny, t->textMuted);
            }
        }

        if (i == days - 1 || i % labelStep == 0) {
            int yy, mm, dd;
            days_to_date(today - days + 1 + i, &yy, &mm, &dd);
            wchar_t lb[24];
            if (i == days - 1) {
                copy_text(lb, _countof(lb), L"今天");
            } else {
                swprintf_s(lb, _countof(lb), L"%d/%d", mm, dd);
            }
            draw_text_center(dc, lb, RECT_MAKE(x - ui_scale(app, 14), plot.bottom + ui_scale(app, 6),
                                                x + barW + ui_scale(app, 14),
                                                plot.bottom + ui_scale(app, 24)),
                             app->fTiny, (i == days - 1) ? t->accent : t->textFaint);
        }
    }

    wchar_t footer[128];
    swprintf_s(footer, _countof(footer), L"过去 %d 天共记录 %d 次 · %d 天日均 %.1f 次",
               days, total, days, average);
    draw_text(dc, footer, RECT_MAKE(card.left + ui_scale(app, 20), card.bottom - ui_scale(app, 24),
                                    card.right - ui_scale(app, 20), card.bottom - ui_scale(app, 8)),
              app->fTiny, t->textFaint, DT_SINGLELINE | DT_VCENTER | DT_LEFT);

    if (total == 0) {
        RECT hint = RECT_MAKE(plot.left, plot.top + ui_scale(app, 24),
                              plot.right, plot.top + ui_scale(app, 52));
        draw_text_center(dc, L"记下第一笔，这里就会长出小爪印啦", hint, app->fSmall, t->textMuted);
    }
}

static void paint_recent_card(App *app, HDC dc, RECT card)
{
    Theme *t = &app->theme;
    draw_card(app, dc, card);
    draw_text(dc, L"最近的小记录", RECT_MAKE(card.left + ui_scale(app, 20), card.top + ui_scale(app, 16),
                                          card.right - ui_scale(app, 100), card.top + ui_scale(app, 38)),
              app->fH2, t->accent, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    if (app->entryCount > 0) {
        bool hover = app->hover.kind == HIT_RECENT_ALL;
        draw_text(dc, L"全部 →", app->layout.recentAll, app->fTiny,
                  hover ? t->accentHover : t->accent,
                  DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
    }

    if (app->layout.recentCount == 0) {
        int cx = (card.left + card.right) / 2;
        int cy = (card.top + card.bottom) / 2 - ui_scale(app, 4);
        RECT pill = RECT_MAKE(cx - ui_scale(app, 28), cy - ui_scale(app, 26),
                              cx + ui_scale(app, 28), cy - ui_scale(app, 8));
        draw_pill_icon(dc, pill, t->borderStrong, t->accentSoft);
        draw_text_center(dc, L"还没有小记录喵", RECT_MAKE(card.left + ui_scale(app, 20), cy + ui_scale(app, 2),
                                                       card.right - ui_scale(app, 20), cy + ui_scale(app, 24)),
                         app->fBody, t->textMuted);
        draw_text_center(dc, L"点右上角「记一笔」开始吧", RECT_MAKE(card.left + ui_scale(app, 20), cy + ui_scale(app, 24),
                                                                       card.right - ui_scale(app, 20), cy + ui_scale(app, 44)),
                         app->fTiny, t->textFaint);
        return;
    }

    for (int i = 0; i < app->layout.recentCount; ++i) {
        int idx = data_find(app, app->layout.recentIds[i]);
        if (idx < 0) continue;
        const DoseEntry *e = &app->entries[idx];
        RECT row = app->layout.recentRows[i];
        bool hover = app->hover.kind == HIT_RECENT_ROW && app->hover.index == i;
        if (hover) {
            fill_round(dc, row, ui_scale(app, 9), t->cardAlt);
        }
        wchar_t date[32], time[16];
        swprintf_s(date, _countof(date), L"%02d/%02d", e->month, e->day);
        swprintf_s(time, _countof(time), L"%02d:%02d", e->hour, e->minute);
        draw_text(dc, date, RECT_MAKE(row.left + ui_scale(app, 10), row.top + ui_scale(app, 8),
                                      row.left + ui_scale(app, 58), row.top + ui_scale(app, 28)),
                  app->fSmall, t->textSoft, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
        draw_text(dc, time, RECT_MAKE(row.left + ui_scale(app, 10), row.top + ui_scale(app, 28),
                                      row.left + ui_scale(app, 58), row.top + ui_scale(app, 46)),
                  app->fTiny, t->textFaint, DT_SINGLELINE | DT_VCENTER | DT_LEFT);

        int textX = row.left + ui_scale(app, 62);
        int doseW = ui_scale(app, 62);
        draw_text(dc, e->med, RECT_MAKE(textX, row.top + ui_scale(app, 8),
                                        row.right - doseW - ui_scale(app, 8), row.top + ui_scale(app, 30)),
                  app->fBody, t->text, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);
        wchar_t sub[96];
        if (e->note[0]) {
            swprintf_s(sub, _countof(sub), L"%ls · %ls", e->route, e->note);
        } else {
            swprintf_s(sub, _countof(sub), L"%ls", e->route);
        }
        draw_text(dc, sub, RECT_MAKE(textX, row.top + ui_scale(app, 30),
                                     row.right - doseW - ui_scale(app, 8), row.top + ui_scale(app, 48)),
                  app->fTiny, t->textFaint, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);

        wchar_t amount[32], dose[64];
        format_amount(e->amount, amount, _countof(amount));
        swprintf_s(dose, _countof(dose), L"%ls %ls", amount, e->unit);
        draw_text(dc, dose, RECT_MAKE(row.right - doseW, row.top + ui_scale(app, 8),
                                      row.right - ui_scale(app, 8), row.top + ui_scale(app, 30)),
                  app->fSmall, t->accent, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
        wchar_t route[48];
        swprintf_s(route, _countof(route), L"%ls", e->route);
        RECT tag = RECT_MAKE(row.right - doseW, row.top + ui_scale(app, 33),
                             row.right - ui_scale(app, 8), row.top + ui_scale(app, 49));
        draw_text(dc, route, tag, app->fTiny, t->textMuted,
                  DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_END_ELLIPSIS);
    }
}

static void paint_dashboard(App *app, HDC dc)
{
    UiLayout *L = &app->layout;
    Stats st;
    stats_compute(app, &st);

    paint_today_card(app, dc, L->statCards[0], &st);

    wchar_t value[32], sub[96];
    swprintf_s(value, _countof(value), L"%d", st.streak);
    if (st.streak > 0) {
        swprintf_s(sub, _countof(sub), L"每天都有小记录喵");
    } else {
        swprintf_s(sub, _countof(sub), L"从今天开始喵");
    }
    paint_metric_card(app, dc, L->statCards[1], L"连续打卡", value, L"天", sub);

    swprintf_s(value, _countof(value), L"%d", st.days7);
    swprintf_s(sub, _countof(sub), L"有记录的天数喵");
    paint_metric_card(app, dc, L->statCards[2], L"近 7 天", value, L"/ 7 天", sub);

    swprintf_s(value, _countof(value), L"%d", st.total);
    swprintf_s(sub, _countof(sub), L"共 %d 天有记录喵", st.totalDays);
    paint_metric_card(app, dc, L->statCards[3], L"累计小记录", value, L"次", sub);

    paint_chart_card(app, dc, L->chartCard, 14, L"近 14 天的小记录",
                     L"每天记了几次，不区分药物和剂量喵");
    paint_recent_card(app, dc, L->recentCard);
}

/* ------------------------------------------------------------------------- */
/* Records                                                                   */
/* ------------------------------------------------------------------------- */

static void paint_records(App *app, HDC dc)
{
    Theme *t = &app->theme;
    UiLayout *L = &app->layout;
    int y, mo, d;
    date_today(&y, &mo, &d);

    bool monthMode = app->filter == FILTER_MONTH;
    if (monthMode) {
        bool hprev = app->hover.kind == HIT_FILTER_PREV;
        bool hnext = app->hover.kind == HIT_FILTER_NEXT;
        draw_round_icon_button(app, dc, L->filterPrev, 0, hprev);
        draw_round_icon_button(app, dc, L->filterNext, 1, hnext);
        wchar_t label[48];
        swprintf_s(label, _countof(label), L"%d年%d月", app->filterYear, app->filterMonth);
        draw_text_center(dc, label, RECT_MAKE(L->filterPrev.right, L->filterPrev.top,
                                              L->filterNext.left, L->filterPrev.bottom),
                         app->fH3, t->text);

        if (app->filterYear != y || app->filterMonth != mo) {
            draw_soft_button(app, dc, L->filterToday, L"回到本月", app->hover.kind == HIT_FILTER_TODAY);
        }
    } else {
        draw_text(dc, L"全部小记录", RECT_MAKE(L->content.left, L->filterPrev.top,
                                             L->content.left + ui_scale(app, 180), L->filterPrev.bottom),
                  app->fH2, t->text, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    }

    int count = filtered_record_count(app);
    wchar_t countText[48];
    swprintf_s(countText, _countof(countText), L"共 %d 条", count);
    draw_text_right(dc, countText, RECT_MAKE(L->filterMode.left - ui_scale(app, 110),
                                             L->filterPrev.top, L->filterMode.left - ui_scale(app, 10),
                                             L->filterPrev.bottom),
                    app->fTiny, t->textMuted);

    draw_outline_button(app, dc, L->filterMode,
                        monthMode ? L"看看全部" : L"按月看",
                        app->hover.kind == HIT_FILTER_MODE);

    if (L->recordCount == 0) {
        int cx = L->content.left + (L->content.right - L->content.left) / 2;
        int cy = L->recordList.top + rect_h(L->recordList) / 2 - ui_scale(app, 8);
        RECT pill = RECT_MAKE(cx - ui_scale(app, 34), cy - ui_scale(app, 40),
                              cx + ui_scale(app, 34), cy - ui_scale(app, 16));
        draw_pill_icon(dc, pill, t->borderStrong, t->accentSoft);
        const wchar_t *line1 = monthMode ? L"这个月还没有记录喵" : L"还没有任何记录喵";
        draw_text_center(dc, line1, RECT_MAKE(L->content.left, cy, L->content.right, cy + ui_scale(app, 24)),
                         app->fH2, t->textSoft);
        draw_text_center(dc, L"点右上角「记一笔」，写下第一笔喵。",
                         RECT_MAKE(L->content.left, cy + ui_scale(app, 28), L->content.right, cy + ui_scale(app, 50)),
                         app->fSmall, t->textMuted);
        return;
    }

    for (int i = 0; i < L->recordCount; ++i) {
        int idx = data_find(app, L->recordIds[i]);
        if (idx < 0) continue;
        const DoseEntry *e = &app->entries[idx];
        RECT row = L->recordRows[i];
        bool hover = app->hover.kind == HIT_RECORD_ROW && app->hover.index == i;
        fill_round(dc, row, ui_scale(app, 12), hover ? t->cardAlt : t->card);
        stroke_round(dc, row, ui_scale(app, 12), hover ? t->borderStrong : t->border, 1);

        int left = row.left + ui_scale(app, 16);
        wchar_t day[16], monthLine[48], time[16];
        swprintf_s(day, _countof(day), L"%02d", e->day);
        swprintf_s(monthLine, _countof(monthLine), L"%d月 · %ls", e->month,
                   weekday_cn(date_weekday(e->year, e->month, e->day)));
        swprintf_s(time, _countof(time), L"%02d:%02d", e->hour, e->minute);
        draw_text(dc, day, RECT_MAKE(left, row.top + ui_scale(app, 9),
                                     left + ui_scale(app, 42), row.top + ui_scale(app, 37)),
                  app->fH2, t->text, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
        draw_text(dc, monthLine, RECT_MAKE(left, row.top + ui_scale(app, 39),
                                           left + ui_scale(app, 66), row.top + ui_scale(app, 58)),
                  app->fTiny, t->textMuted, DT_SINGLELINE | DT_VCENTER | DT_LEFT);

        int x = left + ui_scale(app, 78);
        draw_line(dc, x - ui_scale(app, 12), row.top + ui_scale(app, 16),
                  x - ui_scale(app, 12), row.bottom - ui_scale(app, 16), t->border, 1);
        draw_text(dc, time, RECT_MAKE(x, row.top + ui_scale(app, 14),
                                      x + ui_scale(app, 54), row.top + ui_scale(app, 32)),
                  app->fSmall, t->textSoft, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
        RECT routeTag = RECT_MAKE(x, row.top + ui_scale(app, 39),
                                  x + ui_scale(app, 52), row.top + ui_scale(app, 55));
        draw_tag(app, dc, routeTag, e->route, t->accent, t->accentSoft);

        int textX = x + ui_scale(app, 66);
        int rightBlock = row.right - ui_scale(app, 116);
        draw_text(dc, e->med, RECT_MAKE(textX, row.top + ui_scale(app, 12),
                                        rightBlock, row.top + ui_scale(app, 36)),
                  app->fH3, t->text, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);
        if (e->note[0]) {
            draw_text(dc, e->note, RECT_MAKE(textX, row.top + ui_scale(app, 39),
                                             rightBlock, row.top + ui_scale(app, 58)),
                      app->fSmall, t->textMuted, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);
        } else {
            draw_text(dc, L"没有备注喵", RECT_MAKE(textX, row.top + ui_scale(app, 39),
                                                 rightBlock, row.top + ui_scale(app, 58)),
                      app->fSmall, t->textFaint, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
        }

        wchar_t amount[32], dose[64];
        format_amount(e->amount, amount, _countof(amount));
        swprintf_s(dose, _countof(dose), L"%ls %ls", amount, e->unit);
        draw_text_right(dc, dose, RECT_MAKE(rightBlock + ui_scale(app, 8), row.top + ui_scale(app, 13),
                                            row.right - ui_scale(app, 42), row.top + ui_scale(app, 39)),
                        app->fH3, t->accent);
        draw_chevron(dc, row.right - ui_scale(app, 25), (row.top + row.bottom) / 2,
                     ui_scale(app, 4), false, t->textFaint);
    }

    if (app->recordScrollMax > 0) {
        fill_round(dc, L->recordScrollTrack, rect_w(L->recordScrollTrack) / 2, t->cardAlt);
        fill_round(dc, L->recordScrollThumb, rect_w(L->recordScrollThumb) / 2,
                   app->scrollDragging && app->scrollDragKind == 2 ? t->accent : t->borderStrong);
    }
}

/* ------------------------------------------------------------------------- */
/* Trends                                                                    */
/* ------------------------------------------------------------------------- */

static void paint_heatmap(App *app, HDC dc, RECT card)
{
    Theme *t = &app->theme;
    draw_card(app, dc, card);
    draw_text(dc, L"小爪印热力", RECT_MAKE(card.left + ui_scale(app, 20), card.top + ui_scale(app, 16),
                                          card.right - ui_scale(app, 100), card.top + ui_scale(app, 38)),
              app->fH2, t->accent, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    draw_text(dc, L"过去 5 周", RECT_MAKE(card.right - ui_scale(app, 100), card.top + ui_scale(app, 18),
                                          card.right - ui_scale(app, 20), card.top + ui_scale(app, 36)),
              app->fTiny, t->textMuted, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);

    int ty, tm, td;
    date_today(&ty, &tm, &td);
    int today = date_to_days(ty, tm, td);
    int wd = date_weekday(ty, tm, td);
    int mondayOffset = (wd + 6) % 7;
    int start = today - mondayOffset - 28;

    int gap = ui_scale(app, 5);
    int gridTop = card.top + ui_scale(app, 60);
    int availW = rect_w(card) - ui_scale(app, 40);
    int availH = card.bottom - ui_scale(app, 34) - gridTop - ui_scale(app, 16);
    int cell = (availW - 6 * gap) / 7;
    int cellH = (availH - 4 * gap) / 5;
    if (cellH < cell) cell = cellH;
    if (cell > ui_scale(app, 30)) cell = ui_scale(app, 30);
    if (cell < ui_scale(app, 12)) cell = ui_scale(app, 12);
    int gridW = cell * 7 + gap * 6;
    int gridLeft = card.left + (rect_w(card) - gridW) / 2;

    static const wchar_t *weekdays[7] = { L"一", L"二", L"三", L"四", L"五", L"六", L"日" };
    for (int i = 0; i < 7; ++i) {
        int x = gridLeft + i * (cell + gap);
        draw_text_center(dc, weekdays[i], RECT_MAKE(x, gridTop - ui_scale(app, 20),
                                                     x + cell, gridTop - ui_scale(app, 4)),
                         app->fTiny, t->textFaint);
    }

    for (int row = 0; row < 5; ++row) {
        for (int col = 0; col < 7; ++col) {
            int day = start + row * 7 + col;
            int count = (day <= today) ? entries_on_day(app, day) : -1;
            int x = gridLeft + col * (cell + gap);
            int y = gridTop + row * (cell + gap);
            RECT r = RECT_MAKE(x, y, x + cell, y + cell);
            COLORREF bg;
            COLORREF fg = RGB(255, 255, 255);
            if (count < 0) {
                bg = t->cardAlt;
                fg = t->textFaint;
            } else if (count == 0) {
                bg = t->cardAlt;
                fg = t->textFaint;
            } else if (count == 1) {
                bg = mix_color(t->accent, t->card, 62);
            } else if (count == 2) {
                bg = mix_color(t->accent, t->card, 35);
            } else if (count == 3) {
                bg = t->accent;
            } else {
                bg = t->accentDeep;
            }
            fill_round(dc, r, ui_scale(app, 5), bg);
            stroke_round(dc, r, ui_scale(app, 5),
                         count > 0 ? mix_color(bg, t->text, 10) : t->border, 1);
            if (day == today) {
                stroke_round(dc, r, ui_scale(app, 5), t->text, 2);
            }
            if (count > 0 && cell >= ui_scale(app, 18)) {
                wchar_t cv[8];
                swprintf_s(cv, _countof(cv), L"%d", count);
                draw_text_center(dc, cv, r, app->fTiny, fg);
            }
        }
    }

    int legendY = card.bottom - ui_scale(app, 22);
    int legendW = ui_scale(app, 18) + ui_scale(app, 22) + 4 * ui_scale(app, 18) + ui_scale(app, 34);
    int legendX = card.left + (rect_w(card) - legendW) / 2;
    draw_text(dc, L"少", RECT_MAKE(legendX, legendY, legendX + ui_scale(app, 18), legendY + ui_scale(app, 14)),
              app->fTiny, t->textFaint, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    int lx = legendX + ui_scale(app, 22);
    COLORREF legend[4] = {
        t->cardAlt,
        mix_color(t->accent, t->card, 62),
        mix_color(t->accent, t->card, 35),
        t->accent
    };
    for (int i = 0; i < 4; ++i) {
        RECT sw = RECT_MAKE(lx + i * ui_scale(app, 18), legendY + ui_scale(app, 2),
                            lx + i * ui_scale(app, 18) + ui_scale(app, 12), legendY + ui_scale(app, 14));
        fill_round(dc, sw, ui_scale(app, 3), legend[i]);
        stroke_round(dc, sw, ui_scale(app, 3), t->border, 1);
    }
    draw_text(dc, L"多", RECT_MAKE(lx + 4 * ui_scale(app, 18) + ui_scale(app, 2), legendY,
                                   lx + 4 * ui_scale(app, 18) + ui_scale(app, 30), legendY + ui_scale(app, 14)),
              app->fTiny, t->textFaint, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
}

typedef struct {
    wchar_t med[MAX_MED];
    wchar_t unit[MAX_UNIT];
    int count;
    double total;
} MedGroup;

static void paint_meds(App *app, HDC dc, RECT card)
{
    Theme *t = &app->theme;
    draw_card(app, dc, card);
    draw_text(dc, L"常用药", RECT_MAKE(card.left + ui_scale(app, 20), card.top + ui_scale(app, 16),
                                         card.right - ui_scale(app, 120), card.top + ui_scale(app, 38)),
              app->fH2, t->accent, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    draw_text(dc, L"近 30 天", RECT_MAKE(card.right - ui_scale(app, 100), card.top + ui_scale(app, 18),
                                         card.right - ui_scale(app, 20), card.top + ui_scale(app, 36)),
              app->fTiny, t->textMuted, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);

    int ty, tm, td;
    date_today(&ty, &tm, &td);
    int today = date_to_days(ty, tm, td);
    MedGroup groups[8];
    ZeroMemory(groups, sizeof(groups));
    int groupCount = 0;
    for (int i = 0; i < app->entryCount; ++i) {
        const DoseEntry *e = &app->entries[i];
        if (entry_day(e) < today - 29) continue;
        int found = -1;
        for (int g = 0; g < groupCount; ++g) {
            if (wcscmp(groups[g].med, e->med) == 0 && wcscmp(groups[g].unit, e->unit) == 0) {
                found = g;
                break;
            }
        }
        if (found < 0) {
            if (groupCount >= 8) continue;
            found = groupCount++;
            copy_text(groups[found].med, MAX_MED, e->med);
            copy_text(groups[found].unit, MAX_UNIT, e->unit);
        }
        groups[found].count++;
        groups[found].total += e->amount;
    }
    for (int i = 0; i < groupCount; ++i) {
        for (int j = i + 1; j < groupCount; ++j) {
            if (groups[j].count > groups[i].count) {
                MedGroup tmp = groups[i];
                groups[i] = groups[j];
                groups[j] = tmp;
            }
        }
    }

    if (groupCount == 0) {
        draw_text_center(dc, L"最近 30 天还没有记录喵", RECT_MAKE(card.left + ui_scale(app, 20),
                                                                card.top + ui_scale(app, 80),
                                                                card.right - ui_scale(app, 20),
                                                                card.bottom - ui_scale(app, 30)),
                         app->fSmall, t->textMuted);
        return;
    }

    int rows = groupCount < 5 ? groupCount : 5;
    int y = card.top + ui_scale(app, 62);
    for (int i = 0; i < rows; ++i) {
        int rowH = ui_scale(app, 34);
        if (i > 0) {
            draw_line(dc, card.left + ui_scale(app, 20), y,
                      card.right - ui_scale(app, 20), y, t->border, 1);
        }
        fill_round(dc, RECT_MAKE(card.left + ui_scale(app, 20), y + ui_scale(app, 13),
                                 card.left + ui_scale(app, 26), y + ui_scale(app, 19)),
                   ui_scale(app, 3), i == 0 ? t->accent : t->borderStrong);
        draw_text(dc, groups[i].med, RECT_MAKE(card.left + ui_scale(app, 34), y + ui_scale(app, 5),
                                               card.right - ui_scale(app, 220), y + ui_scale(app, 27)),
                  app->fSmall, t->textSoft, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);
        wchar_t total[96], amount[32];
        format_amount(groups[i].total, amount, _countof(amount));
        swprintf_s(total, _countof(total), L"%d 次 · 共 %ls %ls",
                   groups[i].count, amount, groups[i].unit);
        draw_text_right(dc, total, RECT_MAKE(card.right - ui_scale(app, 220), y + ui_scale(app, 5),
                                             card.right - ui_scale(app, 20), y + ui_scale(app, 27)),
                        app->fTiny, t->textMuted);
        y += rowH;
    }
}

static void paint_trends(App *app, HDC dc)
{
    UiLayout *L = &app->layout;
    Stats st;
    stats_compute(app, &st);

    wchar_t value[32], sub[96];
    swprintf_s(value, _countof(value), L"%d", st.last30Count);
    swprintf_s(sub, _countof(sub), L"近 30 天的小记录");
    paint_metric_card(app, dc, L->statCards[0], L"近 30 天", value, L"次", sub);

    swprintf_s(value, _countof(value), L"%d", st.last30Days);
    swprintf_s(sub, _countof(sub), L"有记录的天数喵");
    paint_metric_card(app, dc, L->statCards[1], L"用药天数", value, L"/ 30 天", sub);

    swprintf_s(value, _countof(value), L"%.1f", st.averagePerRecordedDay);
    swprintf_s(sub, _countof(sub), L"每个记录日的平均次数喵");
    paint_metric_card(app, dc, L->statCards[2], L"记录日均", value, L"次", sub);

    swprintf_s(value, _countof(value), L"%d", st.longestStreak);
    swprintf_s(sub, _countof(sub), L"最长连续记录喵");
    paint_metric_card(app, dc, L->statCards[3], L"最长连续", value, L"天", sub);

    paint_chart_card(app, dc, L->trendChartCard, 30, L"近 30 天的小记录",
                     L"每天记了几次，慢慢看见自己的小节奏喵");
    paint_heatmap(app, dc, L->heatmapCard);
    paint_meds(app, dc, L->medsCard);
}

/* ------------------------------------------------------------------------- */
/* Settings                                                                  */
/* ------------------------------------------------------------------------- */

static void paint_settings(App *app, HDC dc)
{
    Theme *t = &app->theme;
    UiLayout *L = &app->layout;

    draw_card(app, dc, L->appearanceCard);
    draw_text(dc, L"小窝外观", RECT_MAKE(L->appearanceCard.left + ui_scale(app, 22),
                                     L->appearanceCard.top + ui_scale(app, 16),
                                     L->appearanceCard.right - ui_scale(app, 120),
                                     L->appearanceCard.top + ui_scale(app, 38)),
              app->fH2, t->accent, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    draw_text(dc, L"夜间猫猫模式", RECT_MAKE(L->appearanceCard.left + ui_scale(app, 22),
                                         L->appearanceCard.top + ui_scale(app, 42),
                                         L->appearanceCard.right - ui_scale(app, 120),
                                         L->appearanceCard.top + ui_scale(app, 62)),
              app->fSmall, t->textMuted, DT_SINGLELINE | DT_VCENTER | DT_LEFT);

    RECT sw = L->themeToggle;
    bool hover = app->hover.kind == HIT_THEME;
    fill_round(dc, sw, rect_h(sw) / 2,
               app->theme.dark ? t->accent : mix_color(t->accentSoft, t->lavender, 18));
    stroke_round(dc, sw, rect_h(sw) / 2, hover ? t->borderStrong : t->border, 1);
    int knobD = rect_h(sw) - ui_scale(app, 8);
    int knobX = app->theme.dark ? sw.right - ui_scale(app, 4) - knobD : sw.left + ui_scale(app, 4);
    HBRUSH kb = CreateSolidBrush(RGB(255, 255, 255));
    HPEN kp = CreatePen(PS_SOLID, 1, mix_color(t->lavender, t->card, 35));
    HGDIOBJ ob = SelectObject(dc, kb);
    HGDIOBJ op = SelectObject(dc, kp);
    Ellipse(dc, knobX, sw.top + ui_scale(app, 4), knobX + knobD, sw.top + ui_scale(app, 4) + knobD);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(kp);
    DeleteObject(kb);

    draw_card(app, dc, L->dataCard);
    draw_text(dc, L"小本本", RECT_MAKE(L->dataCard.left + ui_scale(app, 22), L->dataCard.top + ui_scale(app, 16),
                                     L->dataCard.right - ui_scale(app, 120), L->dataCard.top + ui_scale(app, 38)),
              app->fH2, t->accent, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    draw_text(dc, L"小本本只放在这台电脑上，不会上传到任何地方喵。",
              RECT_MAKE(L->dataCard.left + ui_scale(app, 22), L->dataCard.top + ui_scale(app, 40),
                        L->dataCard.right - ui_scale(app, 22), L->dataCard.top + ui_scale(app, 60)),
              app->fSmall, t->textMuted, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);

    RECT pathBox = RECT_MAKE(L->dataCard.left + ui_scale(app, 22), L->dataCard.top + ui_scale(app, 70),
                             L->dataCard.right - ui_scale(app, 22), L->dataCard.top + ui_scale(app, 108));
    fill_round(dc, pathBox, ui_scale(app, 9), t->field);
    stroke_round(dc, pathBox, ui_scale(app, 9), t->border, 1);
    draw_text(dc, app->dataDir, rect_inset(pathBox, ui_scale(app, 12)), app->fTiny, t->textMuted,
              DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_PATH_ELLIPSIS);

    wchar_t info[128];
    Stats stats;
    stats_compute(app, &stats);
    swprintf_s(info, _countof(info), L"%d 条小记录 · %d 天有记录 · entries.csv",
               app->entryCount, stats.totalDays);
    draw_text(dc, info, RECT_MAKE(L->dataCard.left + ui_scale(app, 22), L->dataCard.top + ui_scale(app, 116),
                                  L->dataCard.right - ui_scale(app, 22), L->dataCard.top + ui_scale(app, 136)),
              app->fTiny, t->textFaint, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);

    draw_soft_button(app, dc, L->exportBtn, L"导出小本本", app->hover.kind == HIT_EXPORT);
    draw_outline_button(app, dc, L->folderBtn, L"打开小窝文件夹", app->hover.kind == HIT_OPEN_FOLDER);
    draw_danger_button(app, dc, L->clearBtn, L"清空小窝", app->hover.kind == HIT_CLEAR_DATA);

    draw_card(app, dc, L->aboutCard);
    draw_text(dc, L"关于这个小窝", RECT_MAKE(L->aboutCard.left + ui_scale(app, 22),
                                              L->aboutCard.top + ui_scale(app, 16),
                                              L->aboutCard.right - ui_scale(app, 120),
                                              L->aboutCard.top + ui_scale(app, 38)),
              app->fH2, t->accent, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    draw_text_right(dc, L"v1.0.0", RECT_MAKE(L->aboutCard.right - ui_scale(app, 110),
                                             L->aboutCard.top + ui_scale(app, 18),
                                             L->aboutCard.right - ui_scale(app, 22),
                                             L->aboutCard.top + ui_scale(app, 36)),
                    app->fTiny, t->textMuted);
    draw_text(dc, L"为 MtF HRT 社群做的小工具喵。记下用药时间、药物和剂量，帮你回看自己的小节奏。",
              RECT_MAKE(L->aboutCard.left + ui_scale(app, 22), L->aboutCard.top + ui_scale(app, 52),
                        L->aboutCard.right - ui_scale(app, 22), L->aboutCard.top + ui_scale(app, 78)),
              app->fSmall, t->textMuted, DT_WORDBREAK | DT_LEFT);
    draw_text(dc, L"本应用仅用于个人记录，不构成医疗建议。用药方案与剂量调整请咨询专业医生，并定期复查。",
              RECT_MAKE(L->aboutCard.left + ui_scale(app, 22), L->aboutCard.top + ui_scale(app, 86),
                        L->aboutCard.right - ui_scale(app, 22), L->aboutCard.top + ui_scale(app, 124)),
              app->fSmall, t->textMuted, DT_WORDBREAK | DT_LEFT);
    draw_text(dc, L"用 C 与 Win32 搭的小窝 · 数据只存本机 · 不联网喵",
              RECT_MAKE(L->aboutCard.left + ui_scale(app, 22), L->aboutCard.bottom - ui_scale(app, 32),
                        L->aboutCard.right - ui_scale(app, 22), L->aboutCard.bottom - ui_scale(app, 14)),
              app->fTiny, t->textFaint, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
}

/* ------------------------------------------------------------------------- */
/* Editor and confirmation dialogs                                           */
/* ------------------------------------------------------------------------- */

static void paint_field_text(App *app, HDC dc, RECT field, const wchar_t *text, bool chevron)
{
    RECT tr = RECT_MAKE(field.left + ui_scale(app, 12), field.top,
                        field.right - (chevron ? ui_scale(app, 32) : ui_scale(app, 12)), field.bottom);
    draw_text(dc, text, tr, app->fEdit, app->theme.text,
              DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);
    if (chevron) {
        draw_chevron(dc, field.right - ui_scale(app, 17), (field.top + field.bottom) / 2,
                     ui_scale(app, 4), false, app->theme.textMuted);
    }
}

static void paint_editor(App *app, HDC dc)
{
    Theme *t = &app->theme;
    UiLayout *L = &app->layout;
    fill_alpha_rect(dc, RECT_MAKE(0, 0, app->width, app->height), t->overlay, 128);

    RECT shadow = rect_offset(L->panel, 0, ui_scale(app, 6));
    fill_round(dc, shadow, ui_scale(app, 18), mix_color(t->bg, RGB(0, 0, 0), 35));
    fill_round(dc, L->panel, ui_scale(app, 18), t->card);
    stroke_round(dc, L->panel, ui_scale(app, 18), t->border, 1);

    draw_text(dc, app->editId ? L"改一改这笔记录" : L"记一笔用药",
              L->modalTitle, app->fH1, t->accent, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    draw_text(dc, L"日期、时间、药物和剂量都可以随时改喵。",
              L->modalSubtitle, app->fTiny, t->textMuted, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    draw_close_x(app, dc, L->modalClose, app->hover.kind == HIT_MODAL_CLOSE);

    bool focusDate = GetFocus() == app->editDate;
    bool focusTime = GetFocus() == app->editTime;
    bool focusMed = GetFocus() == app->editMed;
    bool focusDose = GetFocus() == app->editDose;
    bool focusNote = GetFocus() == app->editNote;

    draw_field_label(app, dc, L->fDate, L"日期");
    draw_field_label(app, dc, L->fTime, L"时间");
    draw_field_label(app, dc, L->fMed, L"药物名称");
    draw_field_label(app, dc, L->fDose, L"剂量");
    draw_field_label(app, dc, L->bUnit, L"单位");
    draw_field_label(app, dc, L->bRoute, L"给药途径");
    draw_field_label(app, dc, L->fNote, L"备注（可选）");

    draw_input_box(app, dc, L->fDate, focusDate);
    draw_input_box(app, dc, L->fTime, focusTime);
    draw_input_box(app, dc, L->fMed, focusMed);
    draw_input_box(app, dc, L->fDose, focusDose);
    draw_input_box(app, dc, L->fNote, focusNote);

    bool todayHover = app->hover.kind == HIT_QUICK_TODAY;
    bool yestHover = app->hover.kind == HIT_QUICK_YESTERDAY;
    fill_round(dc, L->quickToday, ui_scale(app, 10),
               todayHover ? t->accentSoft : t->field);
    fill_round(dc, L->quickYesterday, ui_scale(app, 10),
               yestHover ? t->accentSoft : t->field);
    stroke_round(dc, L->quickToday, ui_scale(app, 10), t->border, 1);
    stroke_round(dc, L->quickYesterday, ui_scale(app, 10), t->border, 1);
    draw_text_center(dc, L"今天", L->quickToday, app->fSmall, todayHover ? t->accent : t->textSoft);
    draw_text_center(dc, L"昨天", L->quickYesterday, app->fSmall, yestHover ? t->accent : t->textSoft);

    draw_input_box(app, dc, L->bPreset, app->hover.kind == HIT_PRESET_BUTTON);
    paint_field_text(app, dc, L->bPreset, L"常用药", true);

    RECT unitBox = L->bUnit;
    fill_round(dc, unitBox, ui_scale(app, 10),
               app->hover.kind == HIT_UNIT_BUTTON ? t->cardAlt : t->field);
    stroke_round(dc, unitBox, ui_scale(app, 10),
                 app->hover.kind == HIT_UNIT_BUTTON ? t->borderStrong : t->border, 1);
    paint_field_text(app, dc, unitBox, kUnits[app->unitSel], true);

    RECT routeBox = L->bRoute;
    fill_round(dc, routeBox, ui_scale(app, 10),
               app->hover.kind == HIT_ROUTE_BUTTON ? t->cardAlt : t->field);
    stroke_round(dc, routeBox, ui_scale(app, 10),
                 app->hover.kind == HIT_ROUTE_BUTTON ? t->borderStrong : t->border, 1);
    paint_field_text(app, dc, routeBox, kRoutes[app->routeSel], true);

    if (app->errorText[0]) {
        draw_text(dc, app->errorText, L->errorRect, app->fSmall, t->danger,
                  DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);
    } else {
        draw_text(dc, L"日期 YYYY-MM-DD · 时间 HH:MM · 小本本只存在这台电脑上喵",
                  L->errorRect, app->fTiny, t->textFaint,
                  DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);
    }

    int footerY = L->panel.bottom - ui_scale(app, 64);
    RECT tip = RECT_MAKE(L->panel.left + ui_scale(app, 34), L->errorRect.bottom + ui_scale(app, 10),
                         L->panel.right - ui_scale(app, 34), L->errorRect.bottom + ui_scale(app, 48));
    if (tip.bottom < footerY - ui_scale(app, 8)) {
        fill_round(dc, tip, ui_scale(app, 10), t->accentSoft);
        stroke_round(dc, tip, ui_scale(app, 10), t->lavender, 1);
        draw_text(dc, L"小贴士", RECT_MAKE(tip.left + ui_scale(app, 14), tip.top,
                                            tip.left + ui_scale(app, 62), tip.bottom),
                  app->fTiny, t->accentDeep, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
        draw_text(dc, L"不同给药途径的剂量不能直接比较，记清楚自己的单位就好喵。",
                  RECT_MAKE(tip.left + ui_scale(app, 64), tip.top,
                            tip.right - ui_scale(app, 12), tip.bottom),
                  app->fTiny, t->textMuted, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);
    }

    draw_line(dc, L->panel.left + ui_scale(app, 34), footerY,
              L->panel.right - ui_scale(app, 34), footerY, t->border, 1);

    if (app->editId) {
        draw_text(dc, L"删掉这条记录", L->modalDelete, app->fSmall, t->danger,
                  DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    }
    draw_outline_button(app, dc, L->modalCancel, L"先不记", app->hover.kind == HIT_MODAL_CANCEL);
    draw_primary_button(app, dc, L->modalSave, L"记好啦",
                        app->hover.kind == HIT_MODAL_SAVE, false);
}

static void paint_confirm(App *app, HDC dc)
{
    Theme *t = &app->theme;
    UiLayout *L = &app->layout;
    fill_alpha_rect(dc, RECT_MAKE(0, 0, app->width, app->height), t->overlay, 92);

    RECT shadow = rect_offset(L->confirmPanel, 0, ui_scale(app, 5));
    fill_round(dc, shadow, ui_scale(app, 16), mix_color(t->bg, RGB(0, 0, 0), 35));
    fill_round(dc, L->confirmPanel, ui_scale(app, 16), t->card);
    stroke_round(dc, L->confirmPanel, ui_scale(app, 16), t->border, 1);

    const wchar_t *title = L"确认一下喵";
    wchar_t message[256];
    if (app->confirm == CONFIRM_DELETE_ENTRY) {
        title = L"要删掉这条记录吗喵？";
        int idx = data_find(app, app->confirmId);
        if (idx >= 0) {
            const DoseEntry *e = &app->entries[idx];
            wchar_t amount[32];
            format_amount(e->amount, amount, _countof(amount));
            swprintf_s(message, _countof(message), L"%d月%d日 %ls · %ls %ls %ls\n删掉以后找不回来啦喵。",
                       e->month, e->day, e->med, amount, e->unit, e->route);
        } else {
            copy_text(message, _countof(message), L"删掉以后找不回来啦喵。");
        }
    } else {
        title = L"要清空小窝吗？";
        swprintf_s(message, _countof(message),
                   L"会把小本本里的全部 %d 条记录都删掉，删掉就找不回来啦。\n建议先导出小本本备份喵。",
                   app->entryCount);
    }

    draw_text(dc, title, RECT_MAKE(L->confirmPanel.left + ui_scale(app, 24), L->confirmPanel.top + ui_scale(app, 22),
                                   L->confirmPanel.right - ui_scale(app, 24), L->confirmPanel.top + ui_scale(app, 50)),
              app->fH2, t->accent, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    draw_text(dc, message, RECT_MAKE(L->confirmPanel.left + ui_scale(app, 24), L->confirmPanel.top + ui_scale(app, 64),
                                     L->confirmPanel.right - ui_scale(app, 24), L->confirmPanel.top + ui_scale(app, 122)),
              app->fSmall, t->textMuted, DT_WORDBREAK | DT_LEFT);

    draw_outline_button(app, dc, L->confirmNo, L"先不记", app->hover.kind == HIT_CONFIRM_NO);
    if (app->confirm == CONFIRM_DELETE_ENTRY) {
        draw_danger_button(app, dc, L->confirmYes, L"删掉", app->hover.kind == HIT_CONFIRM_YES);
    } else {
        draw_danger_button(app, dc, L->confirmYes, L"清空小窝", app->hover.kind == HIT_CONFIRM_YES);
    }
}

static void paint_toast(App *app, HDC dc)
{
    if (!app->toast[0] || GetTickCount64() > app->toastUntil) {
        return;
    }
    Theme *t = &app->theme;
    int tw = text_width(dc, app->fSmall, app->toast);
    int width = tw + ui_scale(app, 54);
    if (width > app->width - ui_scale(app, 60)) {
        width = app->width - ui_scale(app, 60);
    }
    int height = ui_scale(app, 38);
    int x = (app->width - width) / 2;
    int y = app->height - ui_scale(app, 30) - height;
    RECT r = RECT_MAKE(x, y, x + width, y + height);
    fill_round(dc, r, height / 2, t->accentDeep);
    fill_round(dc, RECT_MAKE(r.left + ui_scale(app, 14), r.top + ui_scale(app, 13),
                             r.left + ui_scale(app, 26), r.top + ui_scale(app, 25)),
               ui_scale(app, 6), RGB(255, 255, 255));
    draw_check(dc, r.left + ui_scale(app, 20), r.top + ui_scale(app, 19), t->accentDeep);
    draw_text(dc, app->toast, RECT_MAKE(r.left + ui_scale(app, 34), r.top, r.right - ui_scale(app, 16), r.bottom),
              app->fSmall, RGB(255, 255, 255), DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);
}

/* ------------------------------------------------------------------------- */
/* Main painting                                                             */
/* ------------------------------------------------------------------------- */

static void paint_view_scrollbar(App *app, HDC dc)
{
    if (!app->layout.hasViewScroll) return;
    Theme *t = &app->theme;
    fill_round(dc, app->layout.viewScrollTrack, rect_w(app->layout.viewScrollTrack) / 2, t->cardAlt);
    COLORREF thumb = (app->scrollDragging && app->scrollDragKind == 1) ? t->accent : t->borderStrong;
    fill_round(dc, app->layout.viewScrollThumb, rect_w(app->layout.viewScrollThumb) / 2, thumb);
}

void ui_paint(App *app, HDC dc, int width, int height)
{
    app->width = width;
    app->height = height;
    ui_layout(app);

    Theme *t = &app->theme;
    fill_gradient_v(dc, RECT_MAKE(0, 0, width, height), t->bgTop, t->bgBottom);
    paint_sidebar(app, dc);
    paint_header(app, dc);

    int saved = SaveDC(dc);
    IntersectClipRect(dc, app->layout.content.left, app->layout.content.top,
                      app->layout.content.right, app->layout.content.bottom);
    switch (app->view) {
    case VIEW_DASHBOARD: paint_dashboard(app, dc); break;
    case VIEW_RECORDS: paint_records(app, dc); break;
    case VIEW_TRENDS: paint_trends(app, dc); break;
    case VIEW_SETTINGS: paint_settings(app, dc); break;
    default: break;
    }
    RestoreDC(dc, saved);

    paint_view_scrollbar(app, dc);

    if (app->editorOpen) {
        paint_editor(app, dc);
    }
    if (app->confirm != CONFIRM_NONE) {
        paint_confirm(app, dc);
    }
    paint_toast(app, dc);
}

/* ------------------------------------------------------------------------- */
/* Editor actions                                                            */
/* ------------------------------------------------------------------------- */

static void trim_wide(wchar_t *s)
{
    if (!s) return;
    wchar_t *start = s;
    while (*start && iswspace(*start)) ++start;
    if (start != s) {
        memmove(s, start, (wcslen(start) + 1) * sizeof(wchar_t));
    }
    size_t n = wcslen(s);
    while (n > 0 && iswspace(s[n - 1])) {
        s[--n] = L'\0';
    }
}

static void get_edit_trimmed(HWND edit, wchar_t *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    buf[0] = L'\0';
    if (edit) {
        GetWindowTextW(edit, buf, (int)cap);
    }
    buf[cap - 1] = L'\0';
    trim_wide(buf);
}

static int index_of_string(const wchar_t *const *items, int count, const wchar_t *value)
{
    for (int i = 0; i < count; ++i) {
        if (wcscmp(items[i], value) == 0) return i;
    }
    return -1;
}

static void set_cue(HWND edit, const wchar_t *text)
{
    if (edit) {
        SendMessageW(edit, EM_SETCUEBANNER, TRUE, (LPARAM)text);
    }
}

static void set_editor_controls_visible(App *app, bool visible)
{
    HWND list[5] = { app->editDate, app->editTime, app->editMed, app->editDose, app->editNote };
    for (int i = 0; i < 5; ++i) {
        if (list[i]) {
            ShowWindow(list[i], visible ? SW_SHOW : SW_HIDE);
        }
    }
}

void ui_place_editor_controls(App *app)
{
    if (!app->editorOpen) {
        set_editor_controls_visible(app, false);
        return;
    }
    UiLayout *L = &app->layout;
    struct { HWND hwnd; RECT r; } fields[5] = {
        { app->editDate, L->fDate },
        { app->editTime, L->fTime },
        { app->editMed, L->fMed },
        { app->editDose, L->fDose },
        { app->editNote, L->fNote }
    };
    for (int i = 0; i < 5; ++i) {
        if (!fields[i].hwnd) continue;
        int insetX = ui_scale(app, 12);
        int insetY = ui_scale(app, 10);
        int x = fields[i].r.left + insetX;
        int y = fields[i].r.top + insetY;
        int w = rect_w(fields[i].r) - insetX * 2;
        int h = rect_h(fields[i].r) - insetY * 2;
        if (w < 10) w = 10;
        if (h < 10) h = 10;
        SetWindowPos(fields[i].hwnd, HWND_TOP, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
}

void ui_open_editor(App *app, int entryId)
{
    if (app->editorOpen) {
        return;
    }
    app->editorOpen = true;
    app->editId = entryId;
    app->errorText[0] = L'\0';
    app->dropdown = DROPDOWN_NONE;

    wchar_t date[32], time[16], med[MAX_MED] = L"", dose[32] = L"", note[MAX_NOTE] = L"";
    int unit = 1, route = 0;
    int y = 0, mo = 0, d = 0, hh = 0, mm = 0;

    if (entryId) {
        int idx = data_find(app, entryId);
        if (idx >= 0) {
            const DoseEntry *e = &app->entries[idx];
            y = e->year; mo = e->month; d = e->day; hh = e->hour; mm = e->minute;
            copy_text(med, _countof(med), e->med);
            copy_text(note, _countof(note), e->note);
            format_amount(e->amount, dose, _countof(dose));
            int ui = index_of_string(kUnits, kUnitCount, e->unit);
            int ri = index_of_string(kRoutes, kRouteCount, e->route);
            if (ui >= 0) unit = ui;
            if (ri >= 0) route = ri;
        } else {
            entryId = 0;
            app->editId = 0;
        }
    }
    if (!entryId) {
        date_today(&y, &mo, &d);
        time_now(&hh, &mm);
        if (app->entryCount > 0) {
            const DoseEntry *last = &app->entries[0];
            copy_text(med, _countof(med), last->med);
            int ui = index_of_string(kUnits, kUnitCount, last->unit);
            int ri = index_of_string(kRoutes, kRouteCount, last->route);
            if (ui >= 0) unit = ui;
            if (ri >= 0) route = ri;
        }
    }

    swprintf_s(date, _countof(date), L"%04d-%02d-%02d", y, mo, d);
    swprintf_s(time, _countof(time), L"%02d:%02d", hh, mm);
    app->unitSel = unit;
    app->routeSel = route;

    SetWindowTextW(app->editDate, date);
    SetWindowTextW(app->editTime, time);
    SetWindowTextW(app->editMed, med);
    SetWindowTextW(app->editDose, dose);
    SetWindowTextW(app->editNote, note);
    set_cue(app->editMed, L"例如：戊酸雌二醇片");
    set_cue(app->editDose, L"输入数字");
    set_cue(app->editNote, L"例如：随早餐服用 / 左右交替贴");

    set_editor_controls_visible(app, true);
    ui_layout(app);
    ui_place_editor_controls(app);
    SetFocus(app->editMed);
    InvalidateRect(app->hwnd, NULL, FALSE);
}

void ui_close_editor(App *app)
{
    if (!app->editorOpen) return;
    ui_close_dropdown(app);
    app->editorOpen = false;
    app->editId = 0;
    app->errorText[0] = L'\0';
    app->confirm = CONFIRM_NONE;
    set_editor_controls_visible(app, false);
    SetFocus(app->hwnd);
    ui_layout(app);
    InvalidateRect(app->hwnd, NULL, FALSE);
}

bool ui_save_editor(App *app)
{
    if (!app->editorOpen) return false;

    wchar_t dateText[32], timeText[16], med[MAX_MED], doseText[32], note[MAX_NOTE];
    get_edit_trimmed(app->editDate, dateText, _countof(dateText));
    get_edit_trimmed(app->editTime, timeText, _countof(timeText));
    get_edit_trimmed(app->editMed, med, _countof(med));
    get_edit_trimmed(app->editDose, doseText, _countof(doseText));
    get_edit_trimmed(app->editNote, note, _countof(note));

    int y, mo, d, hh, mm;
    if (!parse_date_text(dateText, &y, &mo, &d)) {
        copy_text(app->errorText, _countof(app->errorText), L"日期格式有点不对喵，请用 YYYY-MM-DD。");
        InvalidateRect(app->hwnd, NULL, FALSE);
        return false;
    }
    if (!parse_time_text(timeText, &hh, &mm)) {
        copy_text(app->errorText, _countof(app->errorText), L"时间格式有点不对喵，请用 HH:MM。");
        InvalidateRect(app->hwnd, NULL, FALSE);
        return false;
    }
    if (!med[0]) {
        copy_text(app->errorText, _countof(app->errorText), L"还没写药物名称喵。");
        InvalidateRect(app->hwnd, NULL, FALSE);
        SetFocus(app->editMed);
        return false;
    }
    double amount = 0.0;
    if (!parse_amount_text(doseText, &amount)) {
        copy_text(app->errorText, _countof(app->errorText), L"剂量要填大于 0 的数字喵。");
        InvalidateRect(app->hwnd, NULL, FALSE);
        SetFocus(app->editDose);
        return false;
    }

    DoseEntry entry;
    ZeroMemory(&entry, sizeof(entry));
    entry.year = y;
    entry.month = mo;
    entry.day = d;
    entry.hour = hh;
    entry.minute = mm;
    copy_text(entry.med, _countof(entry.med), med);
    copy_text(entry.unit, _countof(entry.unit),
              (app->unitSel >= 0 && app->unitSel < kUnitCount) ? kUnits[app->unitSel] : L"mg");
    copy_text(entry.route, _countof(entry.route),
              (app->routeSel >= 0 && app->routeSel < kRouteCount) ? kRoutes[app->routeSel] : L"口服");
    copy_text(entry.note, _countof(entry.note), note);
    entry.amount = amount;

    bool wasEdit = app->editId != 0;
    bool ok;
    if (wasEdit) {
        ok = data_update(app, app->editId, &entry);
    } else {
        ok = data_add(app, &entry);
    }
    if (!ok) {
        copy_text(app->errorText, _countof(app->errorText), L"小本本满啦，暂时不能继续添加。");
        InvalidateRect(app->hwnd, NULL, FALSE);
        return false;
    }

    bool saved = data_save(app);
    if (app->view == VIEW_RECORDS && app->filter == FILTER_MONTH) {
        app->filterYear = y;
        app->filterMonth = mo;
        app->recordScroll = 0;
    }

    ui_close_editor(app);
    ui_after_data_change(app);
    if (!saved) {
        ui_show_toast(app, L"记录加上啦，但写文件失败了，检查一下数据目录权限喵");
    } else if (wasEdit) {
        ui_show_toast(app, L"改好啦喵");
    } else {
        ui_show_toast(app, L"记好啦喵 · %d月%d日 %02d:%02d", mo, d, hh, mm);
    }
    return true;
}

void ui_editor_cycle_focus(App *app, bool backwards)
{
    if (!app->editorOpen) return;
    ui_close_dropdown(app);
    HWND list[5] = { app->editMed, app->editDose, app->editNote, app->editDate, app->editTime };
    HWND focus = GetFocus();
    int at = -1;
    for (int i = 0; i < 5; ++i) {
        if (list[i] == focus) { at = i; break; }
    }
    if (at < 0) at = backwards ? 0 : -1;
    int next = backwards ? (at + 4) % 5 : (at + 1) % 5;
    SetFocus(list[next]);
    InvalidateRect(app->hwnd, NULL, FALSE);
}

void ui_confirm(App *app, ConfirmKind kind, int id)
{
    app->confirm = kind;
    app->confirmId = id;
    ui_close_dropdown(app);
    set_editor_controls_visible(app, false);
    ui_layout(app);
    InvalidateRect(app->hwnd, NULL, FALSE);
}

void ui_cancel_confirm(App *app)
{
    if (app->confirm == CONFIRM_NONE) return;
    app->confirm = CONFIRM_NONE;
    if (app->editorOpen) {
        set_editor_controls_visible(app, true);
        ui_place_editor_controls(app);
        SetFocus(app->editMed);
    }
    ui_layout(app);
    InvalidateRect(app->hwnd, NULL, FALSE);
}

void ui_confirm_accept(App *app)
{
    if (app->confirm == CONFIRM_DELETE_ENTRY) {
        bool ok = data_delete(app, app->confirmId);
        bool saved = ok ? data_save(app) : false;
        app->confirm = CONFIRM_NONE;
        ui_close_editor(app);
        ui_after_data_change(app);
        if (ok) {
            ui_show_toast(app, saved ? L"删掉啦喵" : L"删掉啦，但写文件失败了喵");
        }
    } else if (app->confirm == CONFIRM_CLEAR_ALL) {
        data_clear(app);
        bool saved = data_save(app);
        app->confirm = CONFIRM_NONE;
        ui_close_editor(app);
        app->filter = FILTER_MONTH;
        {
            int yy = 0, mm = 0, dd = 0;
            date_today(&yy, &mm, &dd);
            app->filterYear = yy;
            app->filterMonth = mm;
        }
        app->viewScroll = 0;
        app->recordScroll = 0;
        ui_after_data_change(app);
        ui_show_toast(app, saved ? L"小窝清空啦喵" : L"清空啦，但写文件失败了喵");
    }
}

/* ------------------------------------------------------------------------- */
/* Dropdown                                                                  */
/* ------------------------------------------------------------------------- */

static void dropdown_options(App *app)
{
    app->dropdownCount = 0;
    if (app->dropdown == DROPDOWN_PRESET) {
        for (int i = 0; i < MED_PRESET_COUNT; ++i) {
            copy_text(app->dropdownItems[i], _countof(app->dropdownItems[i]), kMedPresets[i].name);
        }
        app->dropdownCount = MED_PRESET_COUNT;
    } else if (app->dropdown == DROPDOWN_UNIT) {
        for (int i = 0; i < kUnitCount && i < 12; ++i) {
            copy_text(app->dropdownItems[i], _countof(app->dropdownItems[i]), kUnits[i]);
        }
        app->dropdownCount = kUnitCount < 12 ? kUnitCount : 12;
    } else if (app->dropdown == DROPDOWN_ROUTE) {
        for (int i = 0; i < kRouteCount && i < 12; ++i) {
            copy_text(app->dropdownItems[i], _countof(app->dropdownItems[i]), kRoutes[i]);
        }
        app->dropdownCount = kRouteCount < 12 ? kRouteCount : 12;
    }
}

void ui_open_dropdown(App *app, DropdownKind kind, RECT anchor)
{
    if (app->dropdown == kind) {
        ui_close_dropdown(app);
        InvalidateRect(app->hwnd, NULL, FALSE);
        return;
    }
    app->dropdown = kind;
    app->dropdownAnchor = anchor;
    dropdown_options(app);

    app->dropdownHover = -1;
    if (kind == DROPDOWN_UNIT) {
        app->dropdownHover = app->unitSel;
    } else if (kind == DROPDOWN_ROUTE) {
        app->dropdownHover = app->routeSel;
    } else {
        wchar_t med[MAX_MED];
        GetWindowTextW(app->editMed, med, _countof(med));
        for (int i = 0; i < app->dropdownCount; ++i) {
            if (wcscmp(med, kMedPresets[i].name) == 0) {
                app->dropdownHover = i;
                break;
            }
        }
    }

    if (!app->hwndDropdown) {
        app->hwndDropdown = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                            L"EstroLogDropdownWindow", L"",
                                            WS_POPUP, 0, 0, 10, 10,
                                            app->hwnd, NULL, app->inst, NULL);
        if (!app->hwndDropdown) {
            app->dropdown = DROPDOWN_NONE;
            return;
        }
    }

    int itemH = ui_scale(app, 38);
    int pad = ui_scale(app, 6);
    int w = ui_scale(app, kind == DROPDOWN_PRESET ? 306 :
                          (kind == DROPDOWN_UNIT ? 156 : 166));
    if (w < rect_w(anchor)) w = rect_w(anchor);
    int h = app->dropdownCount * itemH + pad * 2;

    POINT tl = { anchor.left, anchor.bottom + ui_scale(app, 4) };
    ClientToScreen(app->hwnd, &tl);
    HMONITOR mon = MonitorFromWindow(app->hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    if (tl.x + w > mi.rcWork.right) tl.x = mi.rcWork.right - w;
    if (tl.x < mi.rcWork.left) tl.x = mi.rcWork.left;
    if (tl.y + h > mi.rcWork.bottom) {
        POINT bl = { anchor.left, anchor.top - ui_scale(app, 4) };
        ClientToScreen(app->hwnd, &bl);
        tl.y = bl.y - h;
    }
    if (tl.y < mi.rcWork.top) tl.y = mi.rcWork.top;

    SetWindowPos(app->hwndDropdown, HWND_TOP, tl.x, tl.y, w, h,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(app->hwndDropdown, NULL, TRUE);
    InvalidateRect(app->hwnd, NULL, FALSE);
}

void ui_close_dropdown(App *app)
{
    if (app->dropdown == DROPDOWN_NONE) return;
    app->dropdown = DROPDOWN_NONE;
    app->dropdownHover = -1;
    if (app->hwndDropdown) {
        ShowWindow(app->hwndDropdown, SW_HIDE);
    }
}

void ui_dropdown_paint(App *app, HWND hwnd, HDC dc)
{
    (void)hwnd;
    RECT rc;
    GetClientRect(app->hwndDropdown, &rc);
    Theme *t = &app->theme;
    fill_round(dc, rc, ui_scale(app, 12), t->card);
    stroke_round(dc, rc, ui_scale(app, 12), t->borderStrong, 1);

    int pad = ui_scale(app, 6);
    int itemH = ui_scale(app, 38);
    for (int i = 0; i < app->dropdownCount; ++i) {
        int y = pad + i * itemH;
        RECT row = RECT_MAKE(rc.left + pad, y, rc.right - pad, y + itemH - ui_scale(app, 2));
        bool hover = (i == app->dropdownHover);
        if (hover) {
            fill_round(dc, row, ui_scale(app, 8), t->accentSoft);
        }
        RECT tr = RECT_MAKE(row.left + ui_scale(app, 10), row.top,
                            row.right - ui_scale(app, 28), row.bottom);
        draw_text(dc, app->dropdownItems[i], tr, app->fBody,
                  hover ? t->accent : t->text, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);

        bool selected = false;
        if (app->dropdown == DROPDOWN_UNIT) {
            selected = (i == app->unitSel);
        } else if (app->dropdown == DROPDOWN_ROUTE) {
            selected = (i == app->routeSel);
        } else {
            wchar_t med[MAX_MED];
            GetWindowTextW(app->editMed, med, _countof(med));
            selected = (wcscmp(med, kMedPresets[i].name) == 0);
        }
        if (selected) {
            draw_check(dc, row.right - ui_scale(app, 15), (row.top + row.bottom) / 2, t->accent);
        }
    }
}

void ui_dropdown_move(App *app, int x, int y)
{
    (void)x;
    int pad = ui_scale(app, 6);
    int itemH = ui_scale(app, 38);
    int index = (y - pad) / itemH;
    if (index < 0 || index >= app->dropdownCount) index = -1;
    if (index != app->dropdownHover) {
        app->dropdownHover = index;
        InvalidateRect(app->hwndDropdown, NULL, FALSE);
    }
}

void ui_apply_dropdown_choice(App *app, int index)
{
    if (index < 0 || index >= app->dropdownCount) {
        ui_close_dropdown(app);
        return;
    }
    if (app->dropdown == DROPDOWN_PRESET) {
        const MedPreset *p = &kMedPresets[index];
        SetWindowTextW(app->editMed, p->name);
        int ui = index_of_string(kUnits, kUnitCount, p->unit);
        int ri = index_of_string(kRoutes, kRouteCount, p->route);
        if (ui >= 0) app->unitSel = ui;
        if (ri >= 0) app->routeSel = ri;
        SetFocus(app->editDose);
    } else if (app->dropdown == DROPDOWN_UNIT) {
        app->unitSel = index;
        SetFocus(app->editDose);
    } else if (app->dropdown == DROPDOWN_ROUTE) {
        app->routeSel = index;
        SetFocus(app->editDose);
    }
    ui_close_dropdown(app);
    ui_place_editor_controls(app);
    InvalidateRect(app->hwnd, NULL, FALSE);
    if (app->hwndDropdown) {
        InvalidateRect(app->hwndDropdown, NULL, FALSE);
    }
}

void ui_dropdown_click(App *app, int x, int y)
{
    (void)x;
    int pad = ui_scale(app, 6);
    int itemH = ui_scale(app, 38);
    int index = (y - pad) / itemH;
    if (index >= 0 && index < app->dropdownCount) {
        ui_apply_dropdown_choice(app, index);
    } else {
        ui_close_dropdown(app);
    }
}

/* ------------------------------------------------------------------------- */
/* Toasts, export and timer                                                  */
/* ------------------------------------------------------------------------- */

void ui_show_toast(App *app, const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vswprintf_s(app->toast, _countof(app->toast), fmt, ap);
    va_end(ap);
    app->toastUntil = GetTickCount64() + 2800;
    InvalidateRect(app->hwnd, NULL, FALSE);
}

void ui_tick(App *app)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    int minute = st.wHour * 60 + st.wMinute;
    if (minute != app->lastMinute) {
        app->lastMinute = minute;
        InvalidateRect(app->hwnd, NULL, FALSE);
    }
    if (app->toast[0] && GetTickCount64() > app->toastUntil) {
        app->toast[0] = L'\0';
        InvalidateRect(app->hwnd, NULL, FALSE);
    }
}

static void do_export(App *app)
{
    wchar_t file[MAX_PATH];
    SYSTEMTIME st;
    GetLocalTime(&st);
    swprintf_s(file, _countof(file), L"EstroLog_%04d-%02d-%02d.csv",
               st.wYear, st.wMonth, st.wDay);
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = app->hwnd;
    ofn.lpstrFilter = L"CSV 文件 (*.csv)\0*.csv\0所有文件 (*.*)\0*.*\0\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = _countof(file);
    ofn.lpstrDefExt = L"csv";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    ofn.lpstrTitle = L"导出 EstroLog 记录";
    if (GetSaveFileNameW(&ofn)) {
        if (data_export_csv(app, file)) {
            ui_show_toast(app, L"小本本导出好啦喵");
        } else {
            ui_show_toast(app, L"导出失败喵，检查一下目标文件夹权限");
        }
    }
}

void ui_after_data_change(App *app)
{
    ui_layout(app);
    InvalidateRect(app->hwnd, NULL, FALSE);
}

void ui_update_window_title(App *app)
{
    if (app->hwnd) {
        SetWindowTextW(app->hwnd, APP_TITLE);
    }
}

/* ------------------------------------------------------------------------- */
/* Hit testing and interaction                                               */
/* ------------------------------------------------------------------------- */

static Hit make_hit(HitKind kind, int index)
{
    Hit hit;
    hit.kind = kind;
    hit.index = index;
    return hit;
}

Hit ui_hit_test(App *app, int x, int y)
{
    UiLayout *L = &app->layout;

    if (app->confirm != CONFIRM_NONE) {
        if (hit_rect(L->confirmYes, x, y)) return make_hit(HIT_CONFIRM_YES, 0);
        if (hit_rect(L->confirmNo, x, y)) return make_hit(HIT_CONFIRM_NO, 0);
        return make_hit(HIT_NONE, 0);
    }

    if (app->editorOpen) {
        if (hit_rect(L->modalClose, x, y)) return make_hit(HIT_MODAL_CLOSE, 0);
        if (hit_rect(L->modalSave, x, y)) return make_hit(HIT_MODAL_SAVE, 0);
        if (hit_rect(L->modalCancel, x, y)) return make_hit(HIT_MODAL_CANCEL, 0);
        if (app->editId && hit_rect(L->modalDelete, x, y)) return make_hit(HIT_MODAL_DELETE, 0);
        if (hit_rect(L->quickToday, x, y)) return make_hit(HIT_QUICK_TODAY, 0);
        if (hit_rect(L->quickYesterday, x, y)) return make_hit(HIT_QUICK_YESTERDAY, 0);
        if (hit_rect(L->bPreset, x, y)) return make_hit(HIT_PRESET_BUTTON, 0);
        if (hit_rect(L->bUnit, x, y)) return make_hit(HIT_UNIT_BUTTON, 0);
        if (hit_rect(L->bRoute, x, y)) return make_hit(HIT_ROUTE_BUTTON, 0);
        return make_hit(HIT_NONE, 0);
    }

    for (int i = 0; i < VIEW_COUNT; ++i) {
        if (hit_rect(L->nav[i], x, y)) return make_hit(HIT_NAV, i);
    }
    if (hit_rect(L->addBtn, x, y)) return make_hit(HIT_ADD, 0);
    if (L->hasViewScroll) {
        if (hit_rect(L->viewScrollThumb, x, y)) return make_hit(HIT_VIEW_SCROLL_THUMB, 0);
        if (hit_rect(L->viewScrollTrack, x, y)) return make_hit(HIT_VIEW_SCROLL_TRACK, 0);
    }

    switch (app->view) {
    case VIEW_DASHBOARD:
        if (app->entryCount > 0 && hit_rect(L->recentAll, x, y)) return make_hit(HIT_RECENT_ALL, 0);
        for (int i = 0; i < L->recentCount; ++i) {
            if (hit_rect(L->recentRows[i], x, y)) return make_hit(HIT_RECENT_ROW, i);
        }
        break;
    case VIEW_RECORDS:
        if (hit_rect(L->filterPrev, x, y)) return make_hit(HIT_FILTER_PREV, 0);
        if (hit_rect(L->filterNext, x, y)) return make_hit(HIT_FILTER_NEXT, 0);
        if (hit_rect(L->filterMode, x, y)) return make_hit(HIT_FILTER_MODE, 0);
        if (app->filter == FILTER_MONTH && hit_rect(L->filterToday, x, y)) {
            return make_hit(HIT_FILTER_TODAY, 0);
        }
        if (app->recordScrollMax > 0) {
            if (hit_rect(L->recordScrollThumb, x, y)) return make_hit(HIT_RECORD_SCROLL_THUMB, 0);
            if (hit_rect(L->recordScrollTrack, x, y)) return make_hit(HIT_RECORD_SCROLL_TRACK, 0);
        }
        for (int i = 0; i < L->recordCount; ++i) {
            if (hit_rect(L->recordRows[i], x, y)) return make_hit(HIT_RECORD_ROW, i);
        }
        break;
    case VIEW_SETTINGS:
        if (hit_rect(L->themeToggle, x, y)) return make_hit(HIT_THEME, 0);
        if (hit_rect(L->exportBtn, x, y)) return make_hit(HIT_EXPORT, 0);
        if (hit_rect(L->folderBtn, x, y)) return make_hit(HIT_OPEN_FOLDER, 0);
        if (hit_rect(L->clearBtn, x, y)) return make_hit(HIT_CLEAR_DATA, 0);
        break;
    default:
        break;
    }
    return make_hit(HIT_NONE, 0);
}

static void update_filter_month(App *app, int delta)
{
    if (app->filter != FILTER_MONTH) return;
    app->filterMonth += delta;
    if (app->filterMonth < 1) { app->filterMonth = 12; --app->filterYear; }
    if (app->filterMonth > 12) { app->filterMonth = 1; ++app->filterYear; }
    if (app->filterYear < 1900) app->filterYear = 1900;
    if (app->filterYear > 2200) app->filterYear = 2200;
    app->recordScroll = 0;
    ui_layout(app);
    InvalidateRect(app->hwnd, NULL, FALSE);
}

static void start_scroll_drag(App *app, int kind, int y)
{
    app->scrollDragging = true;
    app->scrollDragKind = kind;
    app->scrollDragStartY = y;
    app->scrollDragStartValue = kind == 1 ? app->viewScroll : app->recordScroll;
}

void ui_on_click(App *app, int x, int y)
{
    UiLayout *L = &app->layout;

    if (app->confirm != CONFIRM_NONE) {
        Hit hit = ui_hit_test(app, x, y);
        if (hit.kind == HIT_CONFIRM_YES) {
            ui_confirm_accept(app);
        } else if (hit.kind == HIT_CONFIRM_NO) {
            ui_cancel_confirm(app);
        }
        return;
    }

    if (app->editorOpen) {
        if (app->dropdown != DROPDOWN_NONE) {
            ui_close_dropdown(app);
            InvalidateRect(app->hwnd, NULL, FALSE);
            return;
        }
        Hit hit = ui_hit_test(app, x, y);
        switch (hit.kind) {
        case HIT_MODAL_CLOSE:
        case HIT_MODAL_CANCEL:
            ui_close_editor(app);
            break;
        case HIT_MODAL_SAVE:
            ui_save_editor(app);
            break;
        case HIT_MODAL_DELETE:
            ui_confirm(app, CONFIRM_DELETE_ENTRY, app->editId);
            break;
        case HIT_QUICK_TODAY:
        case HIT_QUICK_YESTERDAY: {
            int yy, mm, dd;
            date_today(&yy, &mm, &dd);
            if (hit.kind == HIT_QUICK_YESTERDAY) {
                date_add_days(yy, mm, dd, -1, &yy, &mm, &dd);
            }
            wchar_t date[32];
            swprintf_s(date, _countof(date), L"%04d-%02d-%02d", yy, mm, dd);
            SetWindowTextW(app->editDate, date);
            SetFocus(app->editDate);
            break;
        }
        case HIT_PRESET_BUTTON:
            ui_open_dropdown(app, DROPDOWN_PRESET, L->bPreset);
            break;
        case HIT_UNIT_BUTTON:
            ui_open_dropdown(app, DROPDOWN_UNIT, L->bUnit);
            break;
        case HIT_ROUTE_BUTTON:
            ui_open_dropdown(app, DROPDOWN_ROUTE, L->bRoute);
            break;
        default:
            break;
        }
        InvalidateRect(app->hwnd, NULL, FALSE);
        return;
    }

    Hit hit = ui_hit_test(app, x, y);
    if (hit.kind == HIT_NONE) {
        return;
    }

    switch (hit.kind) {
    case HIT_NAV:
        if (hit.index >= 0 && hit.index < VIEW_COUNT) {
            app->view = (View)hit.index;
            app->viewScroll = 0;
            app->recordScroll = 0;
            ui_layout(app);
            InvalidateRect(app->hwnd, NULL, FALSE);
        }
        break;
    case HIT_ADD:
        ui_open_editor(app, 0);
        break;
    case HIT_RECENT_ALL:
        app->view = VIEW_RECORDS;
        app->filter = FILTER_MONTH;
        {
            int yy = 0, mm = 0, dd = 0;
            date_today(&yy, &mm, &dd);
            app->filterYear = yy;
            app->filterMonth = mm;
        }
        app->recordScroll = 0;
        ui_layout(app);
        InvalidateRect(app->hwnd, NULL, FALSE);
        break;
    case HIT_RECENT_ROW:
        if (hit.index >= 0 && hit.index < L->recentCount) {
            ui_open_editor(app, L->recentIds[hit.index]);
        }
        break;
    case HIT_RECORD_ROW:
        if (hit.index >= 0 && hit.index < L->recordCount) {
            ui_open_editor(app, L->recordIds[hit.index]);
        }
        break;
    case HIT_FILTER_PREV:
        update_filter_month(app, -1);
        break;
    case HIT_FILTER_NEXT:
        update_filter_month(app, 1);
        break;
    case HIT_FILTER_TODAY: {
        int yy, mm, dd;
        date_today(&yy, &mm, &dd);
        app->filterYear = yy;
        app->filterMonth = mm;
        app->recordScroll = 0;
        ui_layout(app);
        InvalidateRect(app->hwnd, NULL, FALSE);
        break;
    }
    case HIT_FILTER_MODE: {
        app->filter = app->filter == FILTER_MONTH ? FILTER_ALL : FILTER_MONTH;
        if (app->filter == FILTER_MONTH) {
            int yy, mm, dd;
            date_today(&yy, &mm, &dd);
            app->filterYear = yy;
            app->filterMonth = mm;
        }
        app->recordScroll = 0;
        ui_layout(app);
        InvalidateRect(app->hwnd, NULL, FALSE);
        break;
    }
    case HIT_THEME:
        ui_toggle_theme(app);
        break;
    case HIT_EXPORT:
        do_export(app);
        break;
    case HIT_OPEN_FOLDER:
        ShellExecuteW(app->hwnd, L"open", app->dataDir, NULL, NULL, SW_SHOWNORMAL);
        break;
    case HIT_CLEAR_DATA:
        ui_confirm(app, CONFIRM_CLEAR_ALL, 0);
        break;
    case HIT_VIEW_SCROLL_THUMB:
        start_scroll_drag(app, 1, y);
        break;
    case HIT_VIEW_SCROLL_TRACK: {
        int page = app->height - ui_scale(app, 120);
        if (y < L->viewScrollThumb.top) app->viewScroll -= page;
        else app->viewScroll += page;
        ui_layout(app);
        InvalidateRect(app->hwnd, NULL, FALSE);
        break;
    }
    case HIT_RECORD_SCROLL_THUMB:
        start_scroll_drag(app, 2, y);
        break;
    case HIT_RECORD_SCROLL_TRACK: {
        int page = rect_h(L->recordList) - ui_scale(app, 80);
        if (y < L->recordScrollThumb.top) app->recordScroll -= page;
        else app->recordScroll += page;
        ui_layout(app);
        InvalidateRect(app->hwnd, NULL, FALSE);
        break;
    }
    default:
        break;
    }
}

void ui_on_mouse_move(App *app, int x, int y)
{
    if (app->scrollDragging) {
        UiLayout *L = &app->layout;
        int diff = y - app->scrollDragStartY;
        if (app->scrollDragKind == 1) {
            int travel = rect_h(L->viewScrollTrack) - rect_h(L->viewScrollThumb);
            if (travel > 0) {
                int value = app->scrollDragStartValue + diff * app->viewScrollMax / travel;
                if (value < 0) value = 0;
                if (value > app->viewScrollMax) value = app->viewScrollMax;
                app->viewScroll = value;
            }
        } else {
            int travel = rect_h(L->recordScrollTrack) - rect_h(L->recordScrollThumb);
            if (travel > 0) {
                int value = app->scrollDragStartValue + diff * app->recordScrollMax / travel;
                if (value < 0) value = 0;
                if (value > app->recordScrollMax) value = app->recordScrollMax;
                app->recordScroll = value;
            }
        }
        ui_layout(app);
        InvalidateRect(app->hwnd, NULL, FALSE);
        return;
    }

    Hit hit = ui_hit_test(app, x, y);
    if (hit.kind != app->hover.kind || hit.index != app->hover.index) {
        app->hover = hit;
        InvalidateRect(app->hwnd, NULL, FALSE);
    }
}

void ui_on_mouse_leave(App *app)
{
    if (app->hover.kind != HIT_NONE || app->hover.index != 0) {
        app->hover.kind = HIT_NONE;
        app->hover.index = 0;
        InvalidateRect(app->hwnd, NULL, FALSE);
    }
}

void ui_on_wheel(App *app, int delta)
{
    if (app->editorOpen || app->confirm != CONFIRM_NONE) {
        return;
    }
    int step = -(delta / WHEEL_DELTA) * ui_scale(app, 62);
    if (app->view == VIEW_RECORDS) {
        app->recordScroll += step;
        ui_layout(app);
    } else if (app->viewScrollMax > 0) {
        app->viewScroll += step;
        ui_layout(app);
    }
    InvalidateRect(app->hwnd, NULL, FALSE);
}
