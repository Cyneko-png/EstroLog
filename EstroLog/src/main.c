#include "app.h"
#include "resource.h"

#include <dwmapi.h>
#include <shellapi.h>
#include <commdlg.h>
#include <objbase.h>
#include <windowsx.h>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "msimg32.lib")
#pragma comment(lib, "uxtheme.lib")

#define MAIN_CLASS      L"EstroLogMainWindow"
#define DROPDOWN_CLASS  L"EstroLogDropdownWindow"
#define IDT_TICK        1

#define ID_EDIT_DATE    1001
#define ID_EDIT_TIME    1002
#define ID_EDIT_MED     1003
#define ID_EDIT_DOSE    1004
#define ID_EDIT_NOTE    1005

static App g_app;
static WNDPROC g_oldEditProc = NULL;

static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
static LRESULT CALLBACK DropdownWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
static LRESULT CALLBACK EditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

static void set_dark_titlebar(HWND hwnd, bool dark)
{
    BOOL value = dark ? TRUE : FALSE;
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &value, sizeof(value)))) {
        DwmSetWindowAttribute(hwnd, 19, &value, sizeof(value));
    }
}

static void create_edit_control(App *app, HWND *out, int id, int limit, const wchar_t *text)
{
    HWND h = CreateWindowExW(0, L"EDIT", text,
                             WS_CHILD | ES_AUTOHSCROLL | ES_LEFT,
                             0, 0, 10, 10, app->hwnd,
                             (HMENU)(INT_PTR)id, app->inst, NULL);
    if (!h) {
        return;
    }
    SendMessageW(h, WM_SETFONT, (WPARAM)app->fEdit, TRUE);
    SendMessageW(h, EM_SETLIMITTEXT, (WPARAM)limit, 0);
    SendMessageW(h, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(0, 0));
    g_oldEditProc = (WNDPROC)SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);
    *out = h;
}

static void create_edit_controls(App *app)
{
    create_edit_control(app, &app->editDate, ID_EDIT_DATE, 10, L"");
    create_edit_control(app, &app->editTime, ID_EDIT_TIME, 5, L"");
    create_edit_control(app, &app->editMed, ID_EDIT_MED, MAX_MED - 1, L"");
    create_edit_control(app, &app->editDose, ID_EDIT_DOSE, 16, L"");
    create_edit_control(app, &app->editNote, ID_EDIT_NOTE, MAX_NOTE - 1, L"");
}

static bool edit_is_child(HWND hwnd)
{
    return hwnd == g_app.editDate || hwnd == g_app.editTime || hwnd == g_app.editMed ||
           hwnd == g_app.editDose || hwnd == g_app.editNote;
}

static void hide_editor_controls(App *app)
{
    HWND list[5] = { app->editDate, app->editTime, app->editMed, app->editDose, app->editNote };
    for (int i = 0; i < 5; ++i) {
        if (list[i]) {
            ShowWindow(list[i], SW_HIDE);
        }
    }
}

static bool point_in_edit(HWND hwnd, int x, int y)
{
    RECT r;
    if (!GetWindowRect(hwnd, &r)) {
        return false;
    }
    POINT pts[2] = { { r.left, r.top }, { r.right, r.bottom } };
    MapWindowPoints(HWND_DESKTOP, GetParent(hwnd), pts, 2);
    RECT cr = { pts[0].x, pts[0].y, pts[1].x, pts[1].y };
    POINT p = { x, y };
    return PtInRect(&cr, p) != FALSE;
}

static LRESULT CALLBACK EditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_KEYDOWN:
        if (g_app.editorOpen) {
            if (g_app.dropdown != DROPDOWN_NONE) {
                if (wParam == VK_DOWN || wParam == VK_UP) {
                    if (g_app.dropdownCount > 0) {
                        int dir = (wParam == VK_DOWN) ? 1 : -1;
                        g_app.dropdownHover += dir;
                        if (g_app.dropdownHover < 0) g_app.dropdownHover = g_app.dropdownCount - 1;
                        if (g_app.dropdownHover >= g_app.dropdownCount) g_app.dropdownHover = 0;
                        InvalidateRect(g_app.hwndDropdown, NULL, FALSE);
                    }
                    return 0;
                }
                if (wParam == VK_RETURN) {
                    if (g_app.dropdownHover >= 0) {
                        ui_apply_dropdown_choice(&g_app, g_app.dropdownHover);
                    }
                    return 0;
                }
                if (wParam == VK_ESCAPE) {
                    ui_close_dropdown(&g_app);
                    InvalidateRect(g_app.hwnd, NULL, FALSE);
                    return 0;
                }
            }
            if (wParam == VK_TAB) {
                ui_editor_cycle_focus(&g_app, (GetKeyState(VK_SHIFT) & 0x8000) != 0);
                return 0;
            }
            if (wParam == VK_RETURN) {
                ui_save_editor(&g_app);
                return 0;
            }
            if (wParam == VK_ESCAPE) {
                ui_close_editor(&g_app);
                InvalidateRect(g_app.hwnd, NULL, FALSE);
                return 0;
            }
            if (wParam == 'S' && (GetKeyState(VK_CONTROL) & 0x8000)) {
                ui_save_editor(&g_app);
                return 0;
            }
        }
        break;
    case WM_SETFOCUS:
        if (g_app.dropdown != DROPDOWN_NONE) {
            ui_close_dropdown(&g_app);
        }
        InvalidateRect(g_app.hwnd, NULL, FALSE);
        break;
    case WM_KILLFOCUS:
        InvalidateRect(g_app.hwnd, NULL, FALSE);
        break;
    case WM_GETDLGCODE:
        return DLGC_WANTALLKEYS | DLGC_WANTTAB;
    default:
        break;
    }
    return CallWindowProcW(g_oldEditProc, hwnd, msg, wParam, lParam);
}

static void switch_view(App *app, View view)
{
    if (view < 0 || view >= VIEW_COUNT || view == app->view) {
        app->view = view;
        return;
    }
    ui_close_dropdown(app);
    app->view = view;
    app->viewScroll = 0;
    app->recordScroll = 0;
    ui_layout(app);
    InvalidateRect(app->hwnd, NULL, FALSE);
}

static void handle_main_key(App *app, WPARAM key)
{
    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;

    if (app->confirm != CONFIRM_NONE) {
        if (key == VK_ESCAPE) {
            ui_cancel_confirm(app);
        }
        return;
    }

    if (app->dropdown != DROPDOWN_NONE) {
        if (key == VK_DOWN || key == VK_UP) {
            if (app->dropdownCount > 0) {
                int dir = (key == VK_DOWN) ? 1 : -1;
                app->dropdownHover += dir;
                if (app->dropdownHover < 0) app->dropdownHover = app->dropdownCount - 1;
                if (app->dropdownHover >= app->dropdownCount) app->dropdownHover = 0;
                InvalidateRect(app->hwndDropdown, NULL, FALSE);
            }
            return;
        }
        if (key == VK_RETURN) {
            if (app->dropdownHover >= 0) {
                ui_apply_dropdown_choice(app, app->dropdownHover);
            }
            return;
        }
        if (key == VK_ESCAPE) {
            ui_close_dropdown(app);
            InvalidateRect(app->hwnd, NULL, FALSE);
            return;
        }
    }

    if (key == VK_ESCAPE) {
        if (app->editorOpen) {
            ui_close_editor(app);
            InvalidateRect(app->hwnd, NULL, FALSE);
        }
        return;
    }
    if (ctrl && key == 'N') {
        if (!app->editorOpen) {
            ui_open_editor(app, 0);
        }
        return;
    }
    if (ctrl && key == 'S' && app->editorOpen) {
        ui_save_editor(app);
        return;
    }
    if (ctrl && key >= '1' && key <= '4') {
        switch_view(app, (View)(key - '1'));
        return;
    }
    if (!app->editorOpen) {
        if (key == VK_LEFT && app->view == VIEW_RECORDS && app->filter == FILTER_MONTH) {
            --app->filterMonth;
            if (app->filterMonth < 1) { app->filterMonth = 12; --app->filterYear; }
            app->recordScroll = 0;
            ui_layout(app);
            InvalidateRect(app->hwnd, NULL, FALSE);
        } else if (key == VK_RIGHT && app->view == VIEW_RECORDS && app->filter == FILTER_MONTH) {
            ++app->filterMonth;
            if (app->filterMonth > 12) { app->filterMonth = 1; ++app->filterYear; }
            app->recordScroll = 0;
            ui_layout(app);
            InvalidateRect(app->hwnd, NULL, FALSE);
        }
    }
}

static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    App *app = &g_app;

    switch (msg) {
    case WM_CREATE: {
        app->hwnd = hwnd;
        app->dpi = GetDpiForWindow(hwnd);
        if (app->dpi == 0) {
            app->dpi = 96;
        }
        ui_create_fonts(app);
        ui_apply_theme(app);
        create_edit_controls(app);
        ui_layout(app);
        SetTimer(hwnd, IDT_TICK, 1000, NULL);
        return 0;
    }
    case WM_SIZE:
        app->width = LOWORD(lParam);
        app->height = HIWORD(lParam);
        ui_layout(app);
        ui_place_editor_controls(app);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) {
            EndPaint(hwnd, &ps);
            return 0;
        }
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, w, h);
        HGDIOBJ old = SelectObject(mem, bmp);
        ui_paint(app, mem, w, h);
        BitBlt(dc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, app->theme.text);
        SetBkColor(dc, app->theme.field);
        return (LRESULT)app->brField;
    }
    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);
        if (!app->mouseTracking) {
            TRACKMOUSEEVENT tme;
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            tme.dwHoverTime = 0;
            TrackMouseEvent(&tme);
            app->mouseTracking = true;
        }
        ui_on_mouse_move(app, x, y);
        return 0;
    }
    case WM_MOUSELEAVE:
        app->mouseTracking = false;
        ui_on_mouse_leave(app);
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hwnd, &p);
            Hit hit = ui_hit_test(app, p.x, p.y);
            if (hit.kind != HIT_NONE) {
                SetCursor(LoadCursorW(NULL, IDC_HAND));
                return TRUE;
            }
            SetCursor(LoadCursorW(NULL, IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);
        bool onEdit = false;
        HWND edits[5] = { app->editDate, app->editTime, app->editMed, app->editDose, app->editNote };
        for (int i = 0; i < 5; ++i) {
            if (edits[i] && point_in_edit(edits[i], x, y)) {
                onEdit = true;
                break;
            }
        }
        if (!onEdit) {
            SetFocus(hwnd);
        }
        SetCapture(hwnd);
        ui_on_click(app, x, y);
        return 0;
    }
    case WM_LBUTTONUP:
        if (GetCapture() == hwnd) {
            ReleaseCapture();
        }
        app->scrollDragging = false;
        return 0;
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        ui_on_wheel(app, delta);
        return 0;
    }
    case WM_KEYDOWN:
        handle_main_key(app, wParam);
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);
        if (id >= ID_EDIT_DATE && id <= ID_EDIT_NOTE) {
            if (code == EN_CHANGE) {
                if (app->errorText[0]) {
                    app->errorText[0] = L'\0';
                    InvalidateRect(hwnd, NULL, FALSE);
                }
            } else if (code == EN_SETFOCUS || code == EN_KILLFOCUS) {
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    }
    case WM_TIMER:
        if (wParam == IDT_TICK) {
            ui_tick(app);
        }
        return 0;
    case WM_DPICHANGED: {
        app->dpi = HIWORD(wParam);
        if (app->dpi == 0) {
            app->dpi = 96;
        }
        ui_destroy_fonts(app);
        ui_create_fonts(app);
        ui_apply_theme(app);
        RECT *sug = (RECT *)lParam;
        SetWindowPos(hwnd, NULL, sug->left, sug->top, sug->right - sug->left,
                     sug->bottom - sug->top, SWP_NOZORDER | SWP_NOACTIVATE);
        HWND edits[5] = { app->editDate, app->editTime, app->editMed, app->editDose, app->editNote };
        for (int i = 0; i < 5; ++i) {
            if (edits[i]) {
                SendMessageW(edits[i], WM_SETFONT, (WPARAM)app->fEdit, TRUE);
            }
        }
        ui_layout(app);
        ui_place_editor_controls(app);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mmi = (MINMAXINFO *)lParam;
        int minW = ui_scale(app, 960);
        int minH = ui_scale(app, 680);
        RECT wa;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        int availW = wa.right - wa.left;
        int availH = wa.bottom - wa.top;
        if (minW > availW - 20) minW = availW - 20;
        if (minH > availH - 20) minH = availH - 20;
        mmi->ptMinTrackSize.x = minW;
        mmi->ptMinTrackSize.y = minH;
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE) {
            if (app->dropdown != DROPDOWN_NONE) {
                ui_close_dropdown(app);
            }
        }
        return 0;
    case WM_CLOSE:
        data_save(app);
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, IDT_TICK);
        ui_close_dropdown(app);
        if (app->hwndDropdown) {
            DestroyWindow(app->hwndDropdown);
            app->hwndDropdown = NULL;
        }
        ui_destroy(app);
        data_free(app);
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static LRESULT CALLBACK DropdownWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    App *app = &g_app;
    switch (msg) {
    case WM_CREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)app);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        ui_dropdown_paint(app, hwnd, mem);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT tme;
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hwnd;
        tme.dwHoverTime = 0;
        TrackMouseEvent(&tme);
        ui_dropdown_move(app, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        return 0;
    }
    case WM_MOUSELEAVE:
        app->dropdownHover = -1;
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_LBUTTONDOWN:
        ui_dropdown_click(app, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
            SetCursor(LoadCursorW(NULL, IDC_HAND));
            return TRUE;
        }
        break;
    case WM_NCHITTEST:
        return HTCLIENT;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static bool option_value(const wchar_t *command_line, const wchar_t *option, wchar_t *out, size_t cap)
{
    out[0] = L'\0';
    if (!command_line) {
        return false;
    }
    const wchar_t *p = wcsstr(command_line, option);
    if (!p) {
        return false;
    }
    p += wcslen(option);
    while (*p == L' ' || *p == L'\t' || *p == L'=') {
        ++p;
    }
    size_t n = 0;
    if (*p == L'"') {
        ++p;
        while (*p && *p != L'"' && n + 1 < cap) {
            out[n++] = *p++;
        }
    } else {
        while (*p && *p != L' ' && *p != L'\t' && n + 1 < cap) {
            out[n++] = *p++;
        }
    }
    out[n] = L'\0';
    return n > 0;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR command_line, int show)
{
    (void)previous;

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    ZeroMemory(&g_app, sizeof(g_app));
    g_app.inst = instance;
    g_app.dpi = GetDpiForSystem();
    if (g_app.dpi == 0) {
        g_app.dpi = 96;
    }
    g_app.running = true;
    g_app.view = VIEW_DASHBOARD;
    g_app.hover.kind = HIT_NONE;
    g_app.dropdownHover = -1;
    g_app.confirm = CONFIRM_NONE;

    if (command_line && wcsstr(command_line, L"--portable")) {
        wchar_t exe[MAX_PATH];
        if (GetModuleFileNameW(NULL, exe, _countof(exe))) {
            wchar_t *slash = wcsrchr(exe, L'\\');
            if (slash) {
                *slash = L'\0';
                swprintf_s(g_app.dataRoot, _countof(g_app.dataRoot), L"%ls\\EstroLogData", exe);
            }
        }
    } else {
        wchar_t dirArg[MAX_PATH];
        if (option_value(command_line, L"--data-dir", dirArg, _countof(dirArg))) {
            copy_text(g_app.dataRoot, _countof(g_app.dataRoot), dirArg);
        }
    }

    g_app.filter = FILTER_MONTH;
    {
        int td = 0;
        date_today(&g_app.filterYear, &g_app.filterMonth, &td);
    }
    data_init(&g_app);
    settings_load(&g_app);
    if (!data_load(&g_app)) {
        int answer = MessageBoxW(NULL,
                                 L"数据文件无法读取，可能已损坏。\n\n是否重新开始并使用空白记录？\n"
                                 L"选择“否”将退出，原文件会保留在原处。",
                                 APP_TITLE, MB_ICONWARNING | MB_YESNO);
        if (answer != IDYES) {
            data_free(&g_app);
            CoUninitialize();
            return 1;
        }
    }

    wchar_t exportPath[MAX_PATH];
    if (option_value(command_line, L"--export-csv", exportPath, _countof(exportPath))) {
        bool ok = data_export_csv(&g_app, exportPath);
        data_free(&g_app);
        CoUninitialize();
        return ok ? 0 : 2;
    }

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP));
    wc.hIconSm = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                   LR_DEFAULTCOLOR);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = MAIN_CLASS;
    RegisterClassExW(&wc);

    WNDCLASSEXW dc;
    ZeroMemory(&dc, sizeof(dc));
    dc.cbSize = sizeof(dc);
    dc.style = CS_DROPSHADOW;
    dc.lpfnWndProc = DropdownWndProc;
    dc.hInstance = instance;
    dc.hCursor = LoadCursorW(NULL, IDC_HAND);
    dc.hbrBackground = NULL;
    dc.lpszClassName = DROPDOWN_CLASS;
    RegisterClassExW(&dc);

    int dpi = g_app.dpi;
    int winW = MulDiv(1280, dpi, 96);
    int winH = MulDiv(860, dpi, 96);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int availW = wa.right - wa.left;
    int availH = wa.bottom - wa.top;
    if (winW > availW - 24) winW = availW - 24;
    if (winH > availH - 24) winH = availH - 24;
    int x = wa.left + (availW - winW) / 2;
    int y = wa.top + (availH - winH) / 2;

    HWND hwnd = CreateWindowExW(0, MAIN_CLASS, APP_TITLE,
                                WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                x, y, winW, winH, NULL, NULL, instance, NULL);
    if (!hwnd) {
        data_free(&g_app);
        CoUninitialize();
        return 1;
    }
    g_app.icon = wc.hIcon;
    set_dark_titlebar(hwnd, g_app.theme.dark);
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CoUninitialize();
    return (int)msg.wParam;
}
