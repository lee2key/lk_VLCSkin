// VLC 3.0 Windows interface. Keeps LK Dark's shaped controller clipped on
// the Skins2 UI thread, before Windows can paint a refreshed slider or clock.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <commctrl.h>
#include <stdbool.h>
typedef struct module_t module_t;
typedef struct module_config_t module_config_t;
#define __PLUGIN__
#define MODULE_STRING "lkedges"
#include "vlc_plugin.h"

static HHOOK events;
static HANDLE stopEvent, worker;
static HWND panel;
static volatile LONG running;
static int last = -1;
static BOOL updating;
static UINT_PTR timer;
static const UINT_PTR id = 0x4C4B31;
static int zone(HWND window, RECT *m) {
  MONITORINFO info = {sizeof(info)};
  POINT p;
  if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST),
                       &info))
    return 0;
  *m = info.rcMonitor;
  if (last > 0 && GetCapture() == window && (GetKeyState(VK_LBUTTON) & 0x8000))
    return last;
  if (!GetCursorPos(&p))
    return 0;
  if (!PtInRect(m, p))
    return 0;
  return p.y < m->top + 40 ? 1 : p.y >= m->bottom - 96 ? 2 : 0;
}
// The middle of the controller is transparent. Displace the inactive
// strip outside the screen even when VLC regenerates the region.
static int origin(RECT m, int height, int z) {
  return z == 1 ? m.top : z == 2 ? m.bottom - height : m.top - 48;
}
static void update(HWND h) {
  if (updating || !running)
    return;
  updating = TRUE;
  RECT m = {0}, r = {0}, box = {0};
  int z = zone(h, &m);
  GetWindowRect(h, &r);
  int w = r.right - r.left, height = r.bottom - r.top;
  if (w > 0 && height > 100) {
    RECT wanted = {0, z == 2 ? height - 96 : 0, z ? w : 0,
                   z == 1   ? 40
                   : z == 2 ? height
                            : 0};
    if (GetSystemMetrics(SM_CMONITORS) > 1 &&
        (GetWindowRgnBox(h, &box) == ERROR || !EqualRect(&box, &wanted))) {
      HRGN region = CreateRectRgnIndirect(&wanted);
      if (!SetWindowRgn(h, region, TRUE))
        DeleteObject(region);
    }
    int y = origin(m, height, z);
    if (r.top != y)
      SetWindowPos(h, NULL, m.left, y, 0, 0,
                   SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSIZE);
    if (z && last != z && IsWindowVisible(h)) {
      POINT cursor;
      GetCursorPos(&cursor);
      PostMessageW(h, WM_MOUSEMOVE, 0,
                   MAKELPARAM(cursor.x - m.left, cursor.y - y));
    }
    last = IsWindowVisible(h) ? z : -1;
  }
  updating = FALSE;
}
// Handle LK's 96px bar directly, so a drag beyond the endpoint never
// reaches the native 200% half of the Skins2 volume curve.
static HWND dragging;
static volatile LONG target = -1;
static HANDLE volumeEvent;
static UINT rowOffset;
static BOOL sliderInput(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                        BOOL fullscreen) {
  if (msg == WM_CANCELMODE || msg == WM_CAPTURECHANGED || msg == WM_NCDESTROY) {
    if (dragging == h)
      dragging = NULL;
    return FALSE;
  }
  if (msg != WM_LBUTTONDOWN && msg != WM_LBUTTONDBLCLK && msg != WM_MOUSEMOVE &&
      msg != WM_LBUTTONUP)
    return FALSE;
  RECT r;
  GetClientRect(h, &r);
  int x = (short)LOWORD(lp) - (r.right - 118);
  int y = (short)HIWORD(lp) - (r.bottom - (fullscreen ? 40 : (int)rowOffset));
  if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
    if (x < -2 || x > 98 || y < -8 || y > 8)
      return FALSE;
    dragging = h;
    SetCapture(h);
  }
  if (dragging != h)
    return FALSE;
  if (x < 0)
    x = 0;
  if (x > 96)
    x = 96;
  InterlockedExchange(&target, x);
  SetEvent(volumeEvent);
  if (msg == WM_LBUTTONUP) {
    dragging = NULL;
    ReleaseCapture();
  }
  return TRUE;
}
static LRESULT CALLBACK normalBar(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                  UINT_PTR token, DWORD_PTR data) {
  if (msg == WM_NCDESTROY || !running)
    RemoveWindowSubclass(h, normalBar, id + 1);
  else if (sliderInput(h, msg, wp, lp, FALSE))
    return 0;
  return DefSubclassProc(h, msg, wp, lp);
}
static LRESULT CALLBACK handler(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                UINT_PTR token, DWORD_PTR data) {
  if (msg == WM_NCDESTROY || !running) {
    KillTimer(h, timer);
    RemoveWindowSubclass(h, handler, id);
    panel = NULL;
    last = -1;
  } else if (!updating) {
    if (sliderInput(h, msg, wp, lp, TRUE))
      return 0;
    if (msg == WM_WINDOWPOSCHANGING) {
      WINDOWPOS *pos = (WINDOWPOS *)lp;
      RECT m, r;
      int z = zone(h, &m);
      GetWindowRect(h, &r);
      if (!(pos->flags & SWP_NOMOVE)) {
        int height = pos->flags & SWP_NOSIZE ? r.bottom - r.top : pos->cy;
        pos->y = origin(m, height, z);
      }
    }
    if (msg == WM_TIMER && wp == timer) {
      update(h);
      return 0;
    }
    if (msg == WM_WINDOWPOSCHANGED || msg == WM_PAINT || msg == WM_SHOWWINDOW ||
        msg == WM_MOUSELEAVE)
      update(h);
  }
  return DefSubclassProc(h, msg, wp, lp);
}
static HWND mainWindow;
static void locate(HWND h) {
  DWORD tid = GetCurrentThreadId();
  if (!running || !h || h == panel || h == mainWindow)
    return;
  DWORD pid;
  WCHAR name[40];
  RECT r;
  if (GetWindowThreadProcessId(h, &pid) != tid ||
      pid != GetCurrentProcessId() || !GetClassNameW(h, name, 40) ||
      lstrcmpW(name, L"SkinWindowClass"))
    return;
  GetWindowRect(h, &r);
  int height = r.bottom - r.top;
  if (!mainWindow && GetWindowRgnBox(h, &r) == SIMPLEREGION && height >= 320) {
    rowOffset = (GetSystemMetrics(SM_CYSCREEN) / 2) * 5 / 100;
    if (SetWindowSubclass(h, normalBar, id + 1, 0))
      mainWindow = h;
  }
  if (panel)
    return;
  MONITORINFO mi = {sizeof(mi)};
  if (!GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi) ||
      height != (mi.rcMonitor.bottom - mi.rcMonitor.top) * 120 / 100 ||
      r.right - r.left != mi.rcMonitor.right - mi.rcMonitor.left)
    return;
  HRGN reg = CreateRectRgn(0, 0, 0, 0);
  BOOL match = GetWindowRgn(h, reg) == COMPLEXREGION &&
               PtInRegion(reg, 20, 39) && !PtInRegion(reg, 20, 40) &&
               !PtInRegion(reg, 20, height - 97) &&
               PtInRegion(reg, 20, height - 96);
  DeleteObject(reg);
  if (!match || !SetWindowSubclass(h, handler, id, 0))
    return;
  panel = h;
  timer = SetTimer(h, id, 16, NULL);
  update(h);
}
// Bind only to the current VLC instance's Skins2 dispatch thread.
static LRESULT CALLBACK dispatch(int code, WPARAM wp, LPARAM lp) {
  if (code >= 0 && (!panel || !mainWindow) && running) {
    const CWPSTRUCT *m = (const CWPSTRUCT *)lp;
    if (m->message == WM_WINDOWPOSCHANGED || m->message == WM_SHOWWINDOW ||
        m->message == WM_PAINT)
      locate(m->hwnd);
  }
  return CallNextHookEx(NULL, code, wp, lp);
}
static BOOL CALLBACK findSkin(HWND h, LPARAM data) {
  DWORD pid = 0;
  DWORD tid = GetWindowThreadProcessId(h, &pid);
  WCHAR name[40];
  if (pid == GetCurrentProcessId() && tid && GetClassNameW(h, name, 40) &&
      !lstrcmpW(name, L"SkinWindowClass")) {
    events = SetWindowsHookExW(WH_CALLWNDPROC, dispatch, NULL, tid);
    if (events)
      return FALSE;
  }
  return TRUE;
}
// VLC 3.x public interface object prefix (vlc_common.h / vlc_interface.h).
typedef struct {
  const char *type;
  char *header;
  int flags;
  bool force;
  void *libvlc, *parent;
} Object;
typedef union {
  float f;
  void *p;
  long long i;
} Value;
typedef int (*Callback)(void *, const char *, Value, Value, void *);
static void *playlist;
static int (*watch)(void *, const char *, Callback, void *);
static void (*unwatch)(void *, const char *, Callback, void *);
static int (*setVolume)(void *, float);
static int (*readVar)(void *, const char *, int, Value *);
static HWND label, output;
static int percent;
static HFONT font;
static int fontSize;
static DWORD hideAt;
static const WCHAR className[] = L"LKDarkVolume";
static int changed(void *obj, const char *name, Value before, Value after,
                   void *data) {
  if (after.f >= 0)
    SetEvent(volumeEvent);
  return 0;
}
static BOOL CALLBACK videoChild(HWND h, LPARAM data) {
  WCHAR name[96];
  if (IsWindowVisible(h) && GetClassNameW(h, name, 96) &&
      !wcsncmp(name, L"VLC video output", 16)) {
    output = h;
    return FALSE;
  }
  return TRUE;
}
static BOOL CALLBACK videoTop(HWND h, LPARAM data) {
  DWORD pid;
  GetWindowThreadProcessId(h, &pid);
  if (pid == GetCurrentProcessId() && IsWindowVisible(h) && !IsIconic(h))
    EnumChildWindows(h, videoChild, 0);
  return !output;
}
static LRESULT CALLBACK paintLabel(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_NCHITTEST)
    return HTTRANSPARENT;
  if (msg == WM_ERASEBKGND)
    return 1;
  if (msg == WM_PAINT) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT r;
    GetClientRect(h, &r);
    FillRect(dc, &r, GetStockObject(BLACK_BRUSH));
    WCHAR text[40];
    wsprintfW(text, L"🔊 %d", percent);
    HFONT old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    DrawTextW(dc, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, old);
    EndPaint(h, &ps);
    return 0;
  }
  return DefWindowProcW(h, msg, wp, lp);
}
static void positionLabel(void) {
  RECT r;
  if (!output || !IsWindowVisible(output) || !GetWindowRect(output, &r) ||
      IsIconic(GetAncestor(output, GA_ROOT))) {
    ShowWindow(label, SW_HIDE);
    hideAt = 0;
    return;
  }
  int size = (r.bottom - r.top + 16) / 32;
  if (size < 14)
    size = 14;
  if (size != fontSize) {
    if (font)
      DeleteObject(font);
    fontSize = size;
    font = CreateFontW(-size, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0,
                       L"Segoe UI Emoji");
  }
  int gap = size * 3 / 4;
  int x = r.left + gap, y = r.top + gap, w = size * 4, h = size * 3 / 2;
  RECT old;
  GetWindowRect(label, &old);
  if (!IsWindowVisible(label) || old.left != x || old.top != y ||
      old.right - old.left != w ||
      !(GetWindowLongW(label, GWL_EXSTYLE) & WS_EX_TOPMOST))
    SetWindowPos(label, HWND_TOPMOST, x, y, w, h,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}
static void volumeUpdate(BOOL show) {
  Value v;
  if (readVar(playlist, "volume", 0x50, &v) || !(v.f >= 0))
    return;
  if (v.f > 1.00001f) {
    setVolume(playlist, 1.f);
    v.f = 1.f;
  }
  percent = (int)(v.f * 100.f + .5f);
  if (!show || !label)
    return;
  output = NULL;
  EnumWindows(videoTop, 0);
  if (!output)
    return;
  WCHAR text[40];
  wsprintfW(text, L"🔊 %d", percent);
  SetWindowTextW(label, text);
  hideAt = GetTickCount() + 1500;
  positionLabel();
  InvalidateRect(label, NULL, FALSE);
  UpdateWindow(label);
}
static DWORD WINAPI bindSkin(void *unused) {
  HINSTANCE self = GetModuleHandleW(NULL);
  WNDCLASSW wc = {0};
  wc.lpfnWndProc = paintLabel;
  wc.hInstance = self;
  wc.lpszClassName = className;
  RegisterClassW(&wc);
  label = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_NOACTIVATE |
                              WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW,
                          className, L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL,
                          self, NULL);
  if (label)
    SetLayeredWindowAttributes(label, 0, 211, LWA_ALPHA);
  HANDLE signals[] = {stopEvent, volumeEvent};
  DWORD started = GetTickCount();
  volumeUpdate(FALSE);
  for (;;) {
    DWORD wait = MsgWaitForMultipleObjects(
        2, signals, FALSE, hideAt || !events ? 40 : INFINITE, QS_ALLINPUT);
    if (wait == WAIT_OBJECT_0 || wait == WAIT_FAILED)
      break;
    if (wait == WAIT_OBJECT_0 + 1) {
      LONG value = InterlockedExchange(&target, -1);
      if (value >= 0)
        setVolume(playlist, value / 96.f);
      volumeUpdate(value >= 0 || GetTickCount() - started > 800);
    }
    if (!events)
      EnumWindows(findSkin, 0);
    MSG m;
    while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
    if (hideAt) {
      if ((LONG)(GetTickCount() - hideAt) >= 0) {
        ShowWindow(label, SW_HIDE);
        hideAt = 0;
      } else
        positionLabel();
    }
  }
  if (events)
    UnhookWindowsHookEx(events);
  if (label)
    DestroyWindow(label);
  if (font)
    DeleteObject(font);
  UnregisterClassW(className, self);
  return 0;
}
static int Open(void *obj) {
  HMODULE core = GetModuleHandleW(L"libvlccore.dll");
  playlist = ((Object *)obj)->parent;
  if (!core || !playlist)
    return -1;
  watch = (void *)GetProcAddress(core, "var_AddCallback");
  unwatch = (void *)GetProcAddress(core, "var_DelCallback");
  setVolume = (void *)GetProcAddress(core, "playlist_VolumeSet");
  readVar = (void *)GetProcAddress(core, "var_GetChecked");
  if (!watch || !unwatch || !setVolume || !readVar ||
      InterlockedExchange(&running, 1))
    return -1;
  stopEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
  volumeEvent = CreateEventW(NULL, FALSE, FALSE, NULL);
  if (stopEvent && volumeEvent && !watch(playlist, "volume", changed, NULL)) {
    worker = CreateThread(NULL, 0, bindSkin, NULL, 0, NULL);
    if (worker)
      return 0;
    unwatch(playlist, "volume", changed, NULL);
  }
  if (stopEvent)
    CloseHandle(stopEvent);
  if (volumeEvent)
    CloseHandle(volumeEvent);
  running = 0;
  return -1;
}
static void Close(void *obj) {
  InterlockedExchange(&running, 0);
  unwatch(playlist, "volume", changed, NULL);
  SetEvent(stopEvent);
  WaitForSingleObject(worker, INFINITE);
  CloseHandle(worker);
  CloseHandle(stopEvent);
  CloseHandle(volumeEvent);
}
vlc_module_begin() set_shortname("LK Dark")
    set_description("LK Dark edge panels") set_capability("interface", 0)
        cannot_unload_broken_library() set_callbacks(Open, Close)
            vlc_module_end()
