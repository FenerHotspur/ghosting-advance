/* GHOSTING - Windows platform layer: window, GDI presentation, keyboard, XInput gamepads,
   waveOut audio, save file and clipboard for room codes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include <windows.h>
#include <mmsystem.h>

static const uint32_t pals[3][4] = {
    { 0xE8E8E0, 0xA0A0A0, 0x505050, 0x101010 },   /* black & white */
    { 0x9BBC0F, 0x77A112, 0x306230, 0x0F380F },   /* original Game Boy (DMG) green */
    { 0xE0F8D0, 0x88C070, 0x346856, 0x081820 },   /* Game Boy Pocket-style soft green */
};
static uint32_t pix[SW * SH];
static uint8_t keys[256];
static HWND hwnd;
static int fullscreen; static WINDOWPLACEMENT wp = { sizeof wp };
static char savepath[MAX_PATH];
#define ABUF 512
static HWAVEOUT hwo; static WAVEHDR hdr[3]; static short abuf[3][ABUF]; static HANDLE aev;
static DWORD WINAPI audio_thread(LPVOID p) {
    (void)p;
    for (;;) {
        for (int i = 0; i < 3; i++) if (hdr[i].dwFlags & WHDR_DONE) {
            audio_fill(abuf[i], ABUF);
            hdr[i].dwFlags &= ~WHDR_DONE;
            waveOutWrite(hwo, &hdr[i], sizeof(WAVEHDR));
        }
        WaitForSingleObject(aev, 20);
    }
    return 0;
}
static void audio_start(void) {
    WAVEFORMATEX wf; memset(&wf, 0, sizeof wf);
    wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 1; wf.nSamplesPerSec = SR; wf.wBitsPerSample = 16;
    wf.nBlockAlign = 2; wf.nAvgBytesPerSec = SR * 2;
    audio_init();
    aev = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (waveOutOpen(&hwo, WAVE_MAPPER, &wf, (DWORD_PTR)aev, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) { hwo = NULL; return; }
    for (int i = 0; i < 3; i++) {
        hdr[i].lpData = (LPSTR)abuf[i]; hdr[i].dwBufferLength = ABUF * 2;
        waveOutPrepareHeader(hwo, &hdr[i], sizeof(WAVEHDR)); hdr[i].dwFlags |= WHDR_DONE;
    }
    CreateThread(NULL, 0, audio_thread, NULL, 0, NULL);
}
void plat_sfx(int id) { if (g_mute < 2 && hwo) audio_sfx(id); }
void plat_save(const char *s) {
    FILE *f = fopen(savepath, "wb"); if (!f) return;
    fputs(s, f); fclose(f);
}
static void load_save(void) {
    const char *ad = getenv("APPDATA"); char dir[MAX_PATH];
    snprintf(dir, sizeof dir, "%s\\Ghosting", ad ? ad : "."); CreateDirectoryA(dir, NULL);
    snprintf(savepath, sizeof savepath, "%s\\save.dat", dir);
    FILE *f = fopen(savepath, "rb"); char buf[1024] = { 0 };
    if (!f) return;
    size_t n = fread(buf, 1, sizeof buf - 1, f); fclose(f); buf[n] = 0;
    if (!game_load_save(buf) && n >= 4 && buf[0] == 'G' && buf[1] == 1) {   /* version 1.x save: keep progress */
        char up[64]; snprintf(up, sizeof up, "G2|u%d|p%d|m%d", buf[2] + 0, buf[3] % 3, n >= 5 ? buf[4] % 3 : 0);
        game_load_save(up);
    }
}
/* room codes travel through the clipboard */
int plat_share(const char *code) {
    size_t n = strlen(code) + 1;
    if (!OpenClipboard(NULL)) return 0;
    EmptyClipboard();
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n);
    if (h) { memcpy(GlobalLock(h), code, n); GlobalUnlock(h); SetClipboardData(CF_TEXT, h); }
    CloseClipboard();
    return h ? 1 : 0;
}
int plat_request_code(char *buf, int max) {
    int n = 0;
    if (!OpenClipboard(NULL)) return 0;
    HANDLE h = GetClipboardData(CF_TEXT);
    if (h) { const char *p = (const char *)GlobalLock(h); if (p) { while (p[n] && n < max) { buf[n] = p[n]; n++; } GlobalUnlock(h); } }
    CloseClipboard();
    return n;
}
static void present(HDC dc) {
    RECT rc; GetClientRect(hwnd, &rc);
    int cw = rc.right, ch = rc.bottom, sc = cw / SW < ch / SH ? cw / SW : ch / SH; if (sc < 1) sc = 1;
    int w = SW * sc, h = SH * sc, x = (cw - w) / 2, y = (ch - h) / 2;
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = SW; bi.bmiHeader.biHeight = -SH;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    if (x > 0) { PatBlt(dc, 0, 0, x, ch, BLACKNESS); PatBlt(dc, x + w, 0, cw - x - w, ch, BLACKNESS); }
    if (y > 0) { PatBlt(dc, 0, 0, cw, y, BLACKNESS); PatBlt(dc, 0, y + h, cw, ch - y - h, BLACKNESS); }
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, x, y, w, h, 0, 0, SW, SH, pix, &bi, DIB_RGB_COLORS, SRCCOPY);
}
static void toggle_fullscreen(void) {
    DWORD st = (DWORD)GetWindowLongPtr(hwnd, GWL_STYLE);
    if (!fullscreen) {
        MONITORINFO mi = { sizeof mi };
        if (GetWindowPlacement(hwnd, &wp) && GetMonitorInfo(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLongPtr(hwnd, GWL_STYLE, st & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            fullscreen = 1;
        }
    } else {
        SetWindowLongPtr(hwnd, GWL_STYLE, st | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(hwnd, &wp);
        SetWindowPos(hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        fullscreen = 0;
    }
}
/* ---------- gamepad: XInput (Xbox controllers and most modern pads) ---------- */
typedef struct { WORD wButtons; BYTE bLeftTrigger, bRightTrigger; SHORT sThumbLX, sThumbLY, sThumbRX, sThumbRY; } XGamepad;
typedef struct { DWORD dwPacketNumber; XGamepad Gamepad; } XState;
typedef struct { WORD wLeftMotorSpeed, wRightMotorSpeed; } XVibration;
typedef DWORD (WINAPI *XGetStateFn)(DWORD, XState *);
typedef DWORD (WINAPI *XSetStateFn)(DWORD, XVibration *);
static XGetStateFn xget; static XSetStateFn xset;
static int padok[4], padscan, rumble;
enum { XB_UP = 0x1, XB_DOWN = 0x2, XB_LEFT = 0x4, XB_RIGHT = 0x8, XB_START = 0x10, XB_BACK = 0x20,
       XB_LB = 0x100, XB_RB = 0x200, XB_A = 0x1000, XB_B = 0x2000, XB_X = 0x4000, XB_Y = 0x8000 };
static void pad_init(void) {
    static const char *dlls[] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
    for (int i = 0; i < 3 && !xget; i++) {
        HMODULE m = LoadLibraryA(dlls[i]);
        if (m) { xget = (XGetStateFn)(void *)GetProcAddress(m, "XInputGetState"); xset = (XSetStateFn)(void *)GetProcAddress(m, "XInputSetState"); }
    }
    for (int i = 0; i < 4; i++) padok[i] = 1;   /* scan everything once at start */
}
static unsigned pad_read(void) {
    unsigned b = 0;
    if (!xget) return 0;
    /* polling an empty slot is slow, so empty slots are re-checked only every 2 seconds (hot-plug) */
    if (++padscan >= 120) { padscan = 0; for (int i = 0; i < 4; i++) padok[i] = 1; }
    for (int i = 0; i < 4; i++) {
        if (!padok[i]) continue;
        XState s; memset(&s, 0, sizeof s);
        if (xget((DWORD)i, &s) != 0) { padok[i] = 0; continue; }
        WORD w = s.Gamepad.wButtons; int lx = s.Gamepad.sThumbLX, ly = s.Gamepad.sThumbLY;
        if ((w & XB_LEFT) || lx < -12000) b |= BTN_LEFT;
        if ((w & XB_RIGHT) || lx > 12000) b |= BTN_RIGHT;
        if ((w & XB_UP) || ly > 16000) b |= BTN_UP;
        if ((w & XB_DOWN) || ly < -16000) b |= BTN_DOWN;
        if (w & XB_A) b |= BTN_A;
        if ((w & (XB_B | XB_X)) || s.Gamepad.bRightTrigger > 60) b |= BTN_B;
        if (w & XB_Y) b |= BTN_RESET;
        if (w & XB_START) b |= BTN_START;
        if (w & XB_BACK) b |= BTN_ESC;
        if (w & XB_LB) b |= BTN_PAL;
        if (w & XB_RB) b |= BTN_MUTE;
    }
    return b;
}
static void pad_rumble(int on) {
    if (!xset) return;
    XVibration v; v.wLeftMotorSpeed = on ? 40000 : 0; v.wRightMotorSpeed = on ? 20000 : 0;
    for (int i = 0; i < 4; i++) if (padok[i]) xset((DWORD)i, &v);
}

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_KEYDOWN: if (w == VK_F11 && !(l & (1 << 30))) toggle_fullscreen(); if (w < 256) keys[w] = 1; return 0;
    case WM_KEYUP: if (w < 256) keys[w] = 0; return 0;
    case WM_SYSKEYDOWN: if (w == VK_RETURN && !(l & (1 << 30))) { toggle_fullscreen(); return 0; } break;
    case WM_KILLFOCUS: memset(keys, 0, sizeof keys); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); present(dc); EndPaint(h, &ps); return 0; }
    case WM_GETMINMAXINFO: ((MINMAXINFO *)l)->ptMinTrackSize.x = SW + 40; ((MINMAXINFO *)l)->ptMinTrackSize.y = SH + 60; return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProc(h, m, w, l);
}
int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cmd, int show) {
    (void)hp; (void)cmd;
    WNDCLASSA wc; memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = wndproc; wc.hInstance = hi; wc.lpszClassName = "GhostingWnd";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.hIcon = LoadIconA(hi, MAKEINTRESOURCEA(1));
    RegisterClassA(&wc);
    RECT wa; SystemParametersInfo(SPI_GETWORKAREA, 0, &wa, 0);
    int sc = (wa.bottom - wa.top - 80) / SH, sx = (wa.right - wa.left - 40) / SW;
    if (sx < sc) sc = sx;
    sc = sc * 3 / 4; if (sc < 2) sc = 2; if (sc > 8) sc = 8;
    RECT r = { 0, 0, SW * sc, SH * sc }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    hwnd = CreateWindowA("GhostingWnd", "GHOSTING", WS_OVERLAPPEDWINDOW,
                         wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh, NULL, NULL, hi, NULL);
    if (!hwnd) return 1;
    g_lang = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_TURKISH;
    load_save();
    audio_start();
    pad_init();
    game_init();
    ShowWindow(hwnd, show);
    timeBeginPeriod(1);
    LARGE_INTEGER fq, last, now; QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&last);
    double acc = 0, step = 1.0 / 60.0;
    while (!g_quit) {
        MSG msg;
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) { if (msg.message == WM_QUIT) g_quit = 1; TranslateMessage(&msg); DispatchMessage(&msg); }
        QueryPerformanceCounter(&now);
        acc += (double)(now.QuadPart - last.QuadPart) / (double)fq.QuadPart; last = now;
        if (acc > 0.25) acc = 0.25;
        int did = 0;
        while (acc >= step) {
            unsigned b = 0;
            if (keys[VK_LEFT] || keys['A']) b |= BTN_LEFT;
            if (keys[VK_RIGHT] || keys['D']) b |= BTN_RIGHT;
            if (keys['Z'] || keys[VK_SPACE]) b |= BTN_A;
            if (keys[VK_UP] || keys['W']) b |= BTN_UP;
            if (keys[VK_DOWN] || keys['S']) b |= BTN_DOWN;
            if (keys['X'] || keys[VK_SHIFT]) b |= BTN_B;
            if (keys[VK_RETURN]) b |= BTN_START;
            if (keys['R']) b |= BTN_RESET;
            if (keys['G']) b |= BTN_PAL;
            if (keys['L']) b |= BTN_LANG;
            if (keys['M']) b |= BTN_MUTE;
            if (keys[VK_ESCAPE]) b |= BTN_ESC;
            b |= pad_read();
            game_update(b); acc -= step; did = 1;
            if (game_just_died()) { rumble = 14; pad_rumble(1); }   /* short buzz on death */
            if (rumble > 0 && --rumble == 0) pad_rumble(0);
        }
        if (did) {
            game_render();
            for (int i = 0; i < SW * SH; i++) pix[i] = pals[g_palette][g_fb[i]];
            HDC dc = GetDC(hwnd); present(dc); ReleaseDC(hwnd, dc);
        }
        Sleep(1);
    }
    pad_rumble(0);
    timeEndPeriod(1);
    return 0;
}
