#include "app.h"

#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include <io.h>
#include <shlobj.h>

const MedPreset kMedPresets[MED_PRESET_COUNT] = {
    { L"戊酸雌二醇片（补佳乐）", L"片", L"口服" },
    { L"雌二醇片（1 mg）",       L"片", L"舌下" },
    { L"雌二醇片（2 mg）",       L"片", L"口服" },
    { L"雌二醇凝胶",             L"g",  L"经皮" },
    { L"雌二醇贴片",             L"贴", L"经皮" },
    { L"雌二醇注射",             L"mg", L"注射" },
    { L"雌二醇鼻喷",             L"喷", L"鼻喷" },
    { L"其他雌激素",             L"mg", L"其他" }
};

const wchar_t *kUnits[] = {
    L"片", L"mg", L"g", L"贴", L"喷", L"泵", L"粒", L"支", L"其他"
};
const int kUnitCount = (int)(sizeof(kUnits) / sizeof(kUnits[0]));

const wchar_t *kRoutes[] = {
    L"口服", L"舌下", L"颊含", L"经皮", L"注射", L"鼻喷", L"其他"
};
const int kRouteCount = (int)(sizeof(kRoutes) / sizeof(kRoutes[0]));

/* ------------------------------------------------------------------------- */
/* Small utilities                                                           */
/* ------------------------------------------------------------------------- */

void copy_text(wchar_t *dst, size_t cap, const wchar_t *src)
{
    if (!dst || cap == 0) {
        return;
    }
    if (!src) {
        dst[0] = L'\0';
        return;
    }
    wcsncpy_s(dst, cap, src, _TRUNCATE);
}

static int cmp_entry_desc(const void *a, const void *b)
{
    const DoseEntry *ea = (const DoseEntry *)a;
    const DoseEntry *eb = (const DoseEntry *)b;
    int da = date_to_days(ea->year, ea->month, ea->day);
    int db = date_to_days(eb->year, eb->month, eb->day);
    if (da != db) {
        return (da < db) ? 1 : -1;
    }
    int ta = ea->hour * 60 + ea->minute;
    int tb = eb->hour * 60 + eb->minute;
    if (ta != tb) {
        return (ta < tb) ? 1 : -1;
    }
    if (ea->id != eb->id) {
        return (ea->id < eb->id) ? 1 : -1;
    }
    return 0;
}

void data_sort(App *app)
{
    if (app->entryCount > 1) {
        qsort(app->entries, (size_t)app->entryCount, sizeof(DoseEntry), cmp_entry_desc);
    }
}

int data_find(const App *app, int id)
{
    for (int i = 0; i < app->entryCount; ++i) {
        if (app->entries[i].id == id) {
            return i;
        }
    }
    return -1;
}

int data_find_index_by_day(const App *app, int dayIndex, int occurrence)
{
    int seen = 0;
    for (int i = 0; i < app->entryCount; ++i) {
        if (entry_day(&app->entries[i]) == dayIndex) {
            if (seen == occurrence) {
                return i;
            }
            ++seen;
        }
    }
    return -1;
}

/* ------------------------------------------------------------------------- */
/* Calendar math (proleptic Gregorian, days since 1970-01-01)                */
/* ------------------------------------------------------------------------- */

int date_to_days(int y, int m, int d)
{
    int yy = y - (m <= 2 ? 1 : 0);
    int era = (yy >= 0 ? yy : yy - 399) / 400;
    unsigned yoe = (unsigned)(yy - era * 400);
    unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097 + (int)doe - 719468;
}

void days_to_date(int z, int *y, int *m, int *d)
{
    z += 719468;
    int era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    int yy = (int)yoe + era * 400;
    unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    unsigned mp = (5u * doy + 2u) / 153u;
    unsigned dd = doy - (153u * mp + 2u) / 5u + 1u;
    unsigned mm = mp + (mp < 10u ? 3u : (unsigned)-9);
    yy += (mm <= 2u) ? 1 : 0;
    if (y) *y = yy;
    if (m) *m = (int)mm;
    if (d) *d = (int)dd;
}

void date_today(int *y, int *m, int *d)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    if (y) *y = st.wYear;
    if (m) *m = st.wMonth;
    if (d) *d = st.wDay;
}

void date_add_days(int y, int m, int d, int delta, int *oy, int *om, int *od)
{
    int z = date_to_days(y, m, d) + delta;
    days_to_date(z, oy, om, od);
}

int date_weekday(int y, int m, int d)
{
    /* 1970-01-01 was a Thursday (4). */
    int z = date_to_days(y, m, d);
    int wd = (z + 4) % 7;
    if (wd < 0) {
        wd += 7;
    }
    return wd;
}

int days_in_month(int y, int m)
{
    static const int days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m < 1 || m > 12) {
        return 0;
    }
    if (m == 2) {
        bool leap = (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
        return leap ? 29 : 28;
    }
    return days[m - 1];
}

bool date_valid(int y, int m, int d)
{
    if (y < 1900 || y > 2200) {
        return false;
    }
    if (m < 1 || m > 12) {
        return false;
    }
    return d >= 1 && d <= days_in_month(y, m);
}

void time_now(int *h, int *m)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    if (h) *h = st.wHour;
    if (m) *m = st.wMinute;
}

int entry_day(const DoseEntry *entry)
{
    return date_to_days(entry->year, entry->month, entry->day);
}

const wchar_t *weekday_cn(int weekday)
{
    static const wchar_t *names[7] = {
        L"周日", L"周一", L"周二", L"周三", L"周四", L"周五", L"周六"
    };
    if (weekday < 0 || weekday > 6) {
        weekday = 0;
    }
    return names[weekday];
}

const wchar_t *month_name_cn(int month)
{
    static const wchar_t *names[12] = {
        L"一月", L"二月", L"三月", L"四月", L"五月", L"六月",
        L"七月", L"八月", L"九月", L"十月", L"十一月", L"十二月"
    };
    if (month < 1 || month > 12) {
        return L"";
    }
    return names[month - 1];
}

void format_date_cn(const wchar_t *prefix, int y, int m, int d, wchar_t *buf, size_t cap)
{
    if (!buf || cap == 0) {
        return;
    }
    swprintf_s(buf, cap, L"%ls%d年%d月%d日", prefix ? prefix : L"", y, m, d);
}

void format_date_short(int y, int m, int d, wchar_t *buf, size_t cap)
{
    (void)y;
    if (!buf || cap == 0) {
        return;
    }
    swprintf_s(buf, cap, L"%d月%d日", m, d);
}

static bool parse_int_token(const wchar_t **p, int *out)
{
    const wchar_t *s = *p;
    while (*s && iswspace(*s)) {
        ++s;
    }
    if (!iswdigit(*s)) {
        return false;
    }
    wchar_t *end = NULL;
    long value = wcstol(s, &end, 10);
    if (end == s) {
        return false;
    }
    *out = (int)value;
    *p = end;
    return true;
}

bool parse_date_text(const wchar_t *text, int *y, int *m, int *d)
{
    if (!text) {
        return false;
    }
    const wchar_t *p = text;
    int yy, mm, dd;
    if (!parse_int_token(&p, &yy)) {
        return false;
    }
    while (*p && (iswspace(*p) || *p == L'-' || *p == L'/' || *p == L'.' ||
                  *p == L'年' || *p == L'月')) {
        ++p;
    }
    if (!parse_int_token(&p, &mm)) {
        return false;
    }
    while (*p && (iswspace(*p) || *p == L'-' || *p == L'/' || *p == L'.' ||
                  *p == L'年' || *p == L'月')) {
        ++p;
    }
    if (!parse_int_token(&p, &dd)) {
        return false;
    }
    while (*p && (iswspace(*p) || *p == L'日' || *p == L'号')) {
        ++p;
    }
    if (*p != L'\0') {
        return false;
    }
    if (!date_valid(yy, mm, dd)) {
        return false;
    }
    if (y) *y = yy;
    if (m) *m = mm;
    if (d) *d = dd;
    return true;
}

bool parse_time_text(const wchar_t *text, int *h, int *m)
{
    if (!text) {
        return false;
    }
    const wchar_t *p = text;
    int hh, mm;
    if (!parse_int_token(&p, &hh)) {
        return false;
    }
    while (*p && (iswspace(*p) || *p == L':' || *p == L'：' || *p == L'.')) {
        ++p;
    }
    if (!parse_int_token(&p, &mm)) {
        if (hh >= 0 && hh < 24) {
            mm = 0;
        } else if (hh <= 2359) {
            mm = hh % 100;
            hh = hh / 100;
        } else {
            return false;
        }
    }
    while (*p && iswspace(*p)) {
        ++p;
    }
    if (*p != L'\0' || hh < 0 || hh > 23 || mm < 0 || mm > 59) {
        return false;
    }
    if (h) *h = hh;
    if (m) *m = mm;
    return true;
}

bool parse_amount_text(const wchar_t *text, double *out)
{
    if (!text) {
        return false;
    }
    const wchar_t *p = text;
    while (*p && iswspace(*p)) {
        ++p;
    }
    if (*p == L'\0') {
        return false;
    }
    wchar_t buffer[64];
    size_t n = 0;
    while (*p && iswspace(*p)) {
        ++p;
    }
    while (*p && n + 1 < _countof(buffer)) {
        buffer[n++] = (*p == L',') ? L'.' : *p;
        ++p;
    }
    buffer[n] = L'\0';
    wchar_t *end = NULL;
    double value = wcstod(buffer, &end);
    while (end && *end && iswspace(*end)) {
        ++end;
    }
    if (end == buffer || !end || *end != L'\0' || !isfinite(value) ||
        value <= 0.0 || value > 99999.0) {
        return false;
    }
    if (out) *out = value;
    return true;
}

void format_amount(double value, wchar_t *buf, size_t cap)
{
    if (!buf || cap == 0) {
        return;
    }
    swprintf_s(buf, cap, L"%.2f", value);
    wchar_t *dot = wcschr(buf, L'.');
    if (dot) {
        wchar_t *end = buf + wcslen(buf);
        while (end > dot + 1 && end[-1] == L'0') {
            --end;
        }
        if (end > dot && end[-1] == L'.') {
            --end;
        }
        *end = L'\0';
    }
}

/* ------------------------------------------------------------------------- */
/* Storage                                                                   */
/* ------------------------------------------------------------------------- */

static bool directory_writable(const wchar_t *dir)
{
    wchar_t probe[MAX_PATH];
    swprintf_s(probe, _countof(probe), L"%ls\\.write-test", dir);
    FILE *f = NULL;
    if (_wfopen_s(&f, probe, L"wb") != 0 || !f) {
        return false;
    }
    fclose(f);
    _wremove(probe);
    return true;
}

static void build_paths(App *app)
{
    if (app->dataRoot[0]) {
        copy_text(app->dataDir, _countof(app->dataDir), app->dataRoot);
    } else {
        PWSTR roaming = NULL;
        if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_RoamingAppData, KF_FLAG_CREATE, NULL, &roaming)) &&
            roaming) {
            swprintf_s(app->dataDir, _countof(app->dataDir), L"%ls\\EstroLog", roaming);
            CoTaskMemFree(roaming);
        } else {
            wchar_t cwd[MAX_PATH];
            if (!GetCurrentDirectoryW(MAX_PATH, cwd)) {
                copy_text(cwd, _countof(cwd), L".");
            }
            swprintf_s(app->dataDir, _countof(app->dataDir), L"%ls\\EstroLogData", cwd);
        }
    }
    CreateDirectoryW(app->dataDir, NULL);
    bool writable = directory_writable(app->dataDir);
    if (!app->dataRoot[0] && !writable) {
        wchar_t exe[MAX_PATH];
        if (GetModuleFileNameW(NULL, exe, _countof(exe))) {
            wchar_t *slash = wcsrchr(exe, L'\\');
            if (slash) {
                *slash = L'\0';
                wchar_t fallback[MAX_PATH];
                swprintf_s(fallback, _countof(fallback), L"%ls\\EstroLogData", exe);
                if ((CreateDirectoryW(fallback, NULL) || GetLastError() == ERROR_ALREADY_EXISTS) &&
                    directory_writable(fallback)) {
                    copy_text(app->dataDir, _countof(app->dataDir), fallback);
                }
            }
        }
    }
    swprintf_s(app->dataFile, _countof(app->dataFile), L"%ls\\entries.csv", app->dataDir);
    swprintf_s(app->settingsFile, _countof(app->settingsFile), L"%ls\\settings.ini", app->dataDir);
}

void data_init(App *app)
{
    app->entries = NULL;
    app->entryCount = 0;
    app->entryCapacity = 0;
    app->nextId = 1;
    build_paths(app);
}

void data_free(App *app)
{
    free(app->entries);
    app->entries = NULL;
    app->entryCount = 0;
    app->entryCapacity = 0;
}

static bool ensure_capacity(App *app, int needed)
{
    if (needed <= app->entryCapacity) {
        return true;
    }
    int cap = app->entryCapacity ? app->entryCapacity * 2 : 32;
    if (cap < needed) {
        cap = needed;
    }
    if (cap > MAX_ENTRIES) {
        cap = MAX_ENTRIES;
    }
    if (needed > MAX_ENTRIES) {
        return false;
    }
    DoseEntry *p = (DoseEntry *)realloc(app->entries, (size_t)cap * sizeof(DoseEntry));
    if (!p) {
        return false;
    }
    app->entries = p;
    app->entryCapacity = cap;
    return true;
}

bool data_add(App *app, const DoseEntry *entry)
{
    if (app->entryCount >= MAX_ENTRIES || !entry) {
        return false;
    }
    if (!ensure_capacity(app, app->entryCount + 1)) {
        return false;
    }
    DoseEntry copy = *entry;
    copy.id = app->nextId++;
    app->entries[app->entryCount++] = copy;
    data_sort(app);
    return true;
}

bool data_update(App *app, int id, const DoseEntry *entry)
{
    int index = data_find(app, id);
    if (index < 0 || !entry) {
        return false;
    }
    DoseEntry copy = *entry;
    copy.id = id;
    app->entries[index] = copy;
    data_sort(app);
    return true;
}

bool data_delete(App *app, int id)
{
    int index = data_find(app, id);
    if (index < 0) {
        return false;
    }
    if (index + 1 < app->entryCount) {
        memmove(&app->entries[index], &app->entries[index + 1],
                (size_t)(app->entryCount - index - 1) * sizeof(DoseEntry));
    }
    --app->entryCount;
    return true;
}

void data_clear(App *app)
{
    app->entryCount = 0;
    app->nextId = 1;
}

static void escape_csv_field(const wchar_t *src, wchar_t *dst, size_t cap)
{
    size_t out = 0;
    bool quote = false;
    if (!src) {
        src = L"";
    }
    for (const wchar_t *p = src; *p; ++p) {
        if (*p == L',' || *p == L'"' || *p == L'\r' || *p == L'\n') {
            quote = true;
            break;
        }
    }
    if (quote && out + 1 < cap) {
        dst[out++] = L'"';
    }
    for (const wchar_t *p = src; *p && out + 2 < cap; ++p) {
        if (*p == L'"') {
            dst[out++] = L'"';
            if (out + 1 < cap) {
                dst[out++] = L'"';
            }
        } else if (*p == L'\r' || *p == L'\n') {
            dst[out++] = L' ';
        } else {
            dst[out++] = *p;
        }
    }
    if (quote && out + 1 < cap) {
        dst[out++] = L'"';
    }
    dst[out] = L'\0';
}

static bool write_utf8_field(FILE *f, const wchar_t *src)
{
    wchar_t escaped[MAX_NOTE * 2 + 4];
    escape_csv_field(src, escaped, _countof(escaped));
    char utf8[MAX_NOTE * 6 + 16];
    int bytes = WideCharToMultiByte(CP_UTF8, 0, escaped, -1, utf8, (int)sizeof(utf8), NULL, NULL);
    if (bytes <= 1) {
        return true;
    }
    return fwrite(utf8, 1, (size_t)bytes - 1, f) == (size_t)bytes - 1;
}

static bool write_entry_csv(FILE *f, const DoseEntry *e)
{
    if (fprintf(f, "%d,%04d-%02d-%02d,%02d:%02d,", e->id,
                e->year, e->month, e->day, e->hour, e->minute) < 0) {
        return false;
    }
    if (!write_utf8_field(f, e->med)) return false;
    if (fputc(',', f) == EOF) return false;
    wchar_t amount_w[64];
    format_amount(e->amount, amount_w, _countof(amount_w));
    char amount_u[64];
    if (WideCharToMultiByte(CP_UTF8, 0, amount_w, -1, amount_u, (int)sizeof(amount_u), NULL, NULL) <= 0) {
        return false;
    }
    if (fputs(amount_u, f) < 0) return false;
    if (fputc(',', f) == EOF) return false;
    if (!write_utf8_field(f, e->unit)) return false;
    if (fputc(',', f) == EOF) return false;
    if (!write_utf8_field(f, e->route)) return false;
    if (fputc(',', f) == EOF) return false;
    if (!write_utf8_field(f, e->note)) return false;
    if (fputc('\n', f) == EOF) return false;
    return true;
}

bool data_save(App *app)
{
    if (!app->dataDir[0]) {
        return false;
    }
    CreateDirectoryW(app->dataDir, NULL);

    wchar_t tmp[MAX_PATH];
    swprintf_s(tmp, _countof(tmp), L"%ls.tmp", app->dataFile);

    FILE *f = NULL;
    if (_wfopen_s(&f, tmp, L"wb") != 0 || !f) {
        return false;
    }
    bool ok = true;
    const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
    if (fwrite(bom, 1, 3, f) != 3) {
        ok = false;
    }
    if (ok && fputs("id,date,time,medication,amount,unit,route,note\r\n", f) < 0) {
        ok = false;
    }
    for (int i = 0; ok && i < app->entryCount; ++i) {
        if (!write_entry_csv(f, &app->entries[i])) {
            ok = false;
        }
    }
    if (ok) {
        if (fflush(f) != 0) {
            ok = false;
        }
    }
    if (ok) {
        int fd = _fileno(f);
        if (fd >= 0) {
            _commit(fd);
        }
    }
    if (fclose(f) != 0) {
        ok = false;
    }
    if (!ok) {
        _wremove(tmp);
        return false;
    }

    wchar_t backup[MAX_PATH];
    swprintf_s(backup, _countof(backup), L"%ls.bak", app->dataFile);
    CopyFileW(app->dataFile, backup, FALSE);
    if (!MoveFileExW(tmp, app->dataFile, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        _wremove(tmp);
        return false;
    }
    return true;
}

static int csv_split(const char *line, char fields[][2048], int max_fields)
{
    int count = 0;
    const char *p = line;
    if (!p) {
        return 0;
    }
    while (*p && *p != '\r' && *p != '\n' && count < max_fields) {
        char *out = fields[count];
        size_t n = 0;
        if (*p == '"') {
            ++p;
            while (*p && n + 1 < 2048) {
                if (*p == '"') {
                    if (p[1] == '"') {
                        out[n++] = '"';
                        p += 2;
                    } else {
                        ++p;
                        break;
                    }
                } else {
                    out[n++] = *p++;
                }
            }
            while (*p && *p != ',' && *p != '\r' && *p != '\n') {
                ++p;
            }
        } else {
            while (*p && *p != ',' && *p != '\r' && *p != '\n' && n + 1 < 2048) {
                out[n++] = *p++;
            }
        }
        out[n] = '\0';
        ++count;
        if (*p == ',') {
            ++p;
        } else {
            break;
        }
    }
    return count;
}

static void trim_ascii(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
}

static void utf8_to_wide(const char *src, wchar_t *dst, size_t cap)
{
    if (!src || !dst || cap == 0) {
        return;
    }
    dst[0] = L'\0';
    if (MultiByteToWideChar(CP_UTF8, 0, src, -1, dst, (int)cap) <= 0) {
        dst[0] = L'\0';
    }
    dst[cap - 1] = L'\0';
}

bool data_load(App *app)
{
    FILE *f = NULL;
    if (_wfopen_s(&f, app->dataFile, L"rb") != 0 || !f) {
        return true; /* first run */
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return false;
    }
    long size = ftell(f);
    if (size < 0 || size > 8 * 1024 * 1024) {
        fclose(f);
        return false;
    }
    rewind(f);
    char *data = (char *)malloc((size_t)size + 1);
    if (!data) {
        fclose(f);
        return false;
    }
    size_t got = fread(data, 1, (size_t)size, f);
    fclose(f);
    data[got] = '\0';

    char *cursor = data;
    if (got >= 3 && (unsigned char)cursor[0] == 0xEF &&
        (unsigned char)cursor[1] == 0xBB && (unsigned char)cursor[2] == 0xBF) {
        cursor += 3;
    }

    data_clear(app);
    int maxId = 0;
    char *line = cursor;
    bool first = true;
    char fields[8][2048];
    while (line && *line) {
        char *next = strchr(line, '\n');
        if (next) {
            *next = '\0';
            ++next;
        }
        trim_ascii(line);
        if (*line) {
            int n = csv_split(line, fields, 8);
            bool header = (n >= 1 && strcmp(fields[0], "id") == 0);
            if (header && first) {
                first = false;
                line = next;
                continue;
            }
            if (!header && n >= 7) {
                int id = atoi(fields[0]);
                int y = 0, mo = 0, d = 0, hh = 0, mm = 0;
                if (sscanf_s(fields[1], "%d-%d-%d", &y, &mo, &d) == 3 &&
                    sscanf_s(fields[2], "%d:%d", &hh, &mm) == 2 &&
                    date_valid(y, mo, d) && hh >= 0 && hh <= 23 && mm >= 0 && mm <= 59) {
                    double amount = atof(fields[4]);
                    if (isfinite(amount) && amount > 0.0 && amount <= 99999.0 &&
                        fields[3][0] && fields[5][0] && fields[6][0] &&
                        ensure_capacity(app, app->entryCount + 1)) {
                        DoseEntry e;
                        ZeroMemory(&e, sizeof(e));
                        e.id = id > 0 ? id : (maxId + 1);
                        e.year = y; e.month = mo; e.day = d;
                        e.hour = hh; e.minute = mm;
                        e.amount = amount;
                        utf8_to_wide(fields[3], e.med, _countof(e.med));
                        utf8_to_wide(fields[5], e.unit, _countof(e.unit));
                        utf8_to_wide(fields[6], e.route, _countof(e.route));
                        utf8_to_wide(n >= 8 ? fields[7] : "", e.note, _countof(e.note));
                        app->entries[app->entryCount++] = e;
                        if (e.id > maxId) {
                            maxId = e.id;
                        }
                    }
                }
            }
        }
        first = false;
        line = next;
    }
    free(data);
    app->nextId = maxId + 1;
    data_sort(app);
    return true;
}

bool data_export_csv(App *app, const wchar_t *path)
{
    if (!path) {
        return false;
    }
    FILE *f = NULL;
    if (_wfopen_s(&f, path, L"wb") != 0 || !f) {
        return false;
    }
    const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
    fwrite(bom, 1, 3, f);
    fputs("日期,时间,药物,剂量,单位,途径,备注\r\n", f);
    bool ok = true;
    for (int i = app->entryCount - 1; i >= 0; --i) {
        const DoseEntry *e = &app->entries[i];
        char date[64];
        sprintf_s(date, sizeof(date), "%04d-%02d-%02d,%02d:%02d,", e->year, e->month, e->day, e->hour, e->minute);
        fputs(date, f);
        if (!write_utf8_field(f, e->med)) { ok = false; break; }
        fputc(',', f);
        wchar_t amount[64];
        format_amount(e->amount, amount, _countof(amount));
        char amount_u[64];
        WideCharToMultiByte(CP_UTF8, 0, amount, -1, amount_u, (int)sizeof(amount_u), NULL, NULL);
        fputs(amount_u, f);
        fputc(',', f);
        if (!write_utf8_field(f, e->unit)) { ok = false; break; }
        fputc(',', f);
        if (!write_utf8_field(f, e->route)) { ok = false; break; }
        fputc(',', f);
        if (!write_utf8_field(f, e->note)) { ok = false; break; }
        fputs("\r\n", f);
    }
    fclose(f);
    return ok;
}

/* ------------------------------------------------------------------------- */
/* Settings                                                                  */
/* ------------------------------------------------------------------------- */

void settings_load(App *app)
{
    FILE *f = NULL;
    app->theme.dark = false;
    if (_wfopen_s(&f, app->settingsFile, L"rb") == 0 && f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            if (strncmp(line, "theme=", 6) == 0) {
                if (strstr(line, "light")) {
                    app->theme.dark = false;
                } else if (strstr(line, "dark")) {
                    app->theme.dark = true;
                }
            }
        }
        fclose(f);
    }
}

void settings_save(const App *app)
{
    FILE *f = NULL;
    if (_wfopen_s(&f, app->settingsFile, L"wb") != 0 || !f) {
        return;
    }
    fprintf(f, "theme=%s\n", app->theme.dark ? "dark" : "light");
    fclose(f);
}

/* ------------------------------------------------------------------------- */
/* Statistics                                                                */
/* ------------------------------------------------------------------------- */

int entries_on_day(const App *app, int dayIndex)
{
    int count = 0;
    for (int i = 0; i < app->entryCount; ++i) {
        if (entry_day(&app->entries[i]) == dayIndex) {
            ++count;
        }
    }
    return count;
}

void stats_compute(const App *app, Stats *out)
{
    ZeroMemory(out, sizeof(*out));
    int ty, tm, td;
    date_today(&ty, &tm, &td);
    int today = date_to_days(ty, tm, td);

    out->total = app->entryCount;
    out->todayCount = entries_on_day(app, today);

    for (int i = 0; i < 7; ++i) {
        if (entries_on_day(app, today - i) > 0) {
            ++out->days7;
        }
    }

    if (out->todayCount > 0) {
        out->streak = 0;
        for (int d = today; d > today - 3650; --d) {
            if (entries_on_day(app, d) > 0) {
                ++out->streak;
            } else {
                break;
            }
        }
    } else if (entries_on_day(app, today - 1) > 0) {
        out->streak = 0;
        for (int d = today - 1; d > today - 3651; --d) {
            if (entries_on_day(app, d) > 0) {
                ++out->streak;
            } else {
                break;
            }
        }
    }

    bool seen30[30];
    ZeroMemory(seen30, sizeof(seen30));
    for (int i = 0; i < app->entryCount; ++i) {
        int day = entry_day(&app->entries[i]);
        if (day >= today - 29 && day <= today) {
            ++out->last30Count;
            int slot = day - (today - 29);
            if (slot >= 0 && slot < 30 && !seen30[slot]) {
                seen30[slot] = true;
                ++out->last30Days;
            }
        }
    }

    int prevDay = INT_MIN;
    int run = 0;
    for (int i = app->entryCount - 1; i >= 0; --i) {
        int day = entry_day(&app->entries[i]);
        if (day != prevDay) {
            if (prevDay == INT_MIN) {
                run = 1;
            } else if (day == prevDay + 1) {
                ++run;
            } else {
                run = 1;
            }
            if (run > out->longestStreak) {
                out->longestStreak = run;
            }
            ++out->totalDays;
            prevDay = day;
        }
    }
    out->averagePerRecordedDay = out->totalDays > 0
        ? (double)out->total / (double)out->totalDays
        : 0.0;
    out->todayEntries = out->todayCount;
}
