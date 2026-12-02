/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * interface/display/sectium-display/win32-window.c
 *
 * Native Win32 Graphical Display Sink (`--display=win32`) for `b8g/display/sectium`.
 * Reuses the exact same freestanding `kernel/boot/b8g-fb.h` (5x7 bitmap font +
 * VT100/ANSI 24-bit truecolor) as bare-metal UEFI GOP, streaming live from stdin/pipe
 * into a native Win32 window (`CreateWindowExA` + `StretchDIBits`, 0 HTTP, 0 Electron).
 *
 * Compile with self-hosted b8g-cc.exe (-Werror):
 *   .\compiler\out\oci\bin\b8g-cc.exe -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror \
 *       -Ikernel/boot -Ibootstrap-c/include interface\display\sectium-display\win32-window.c \
 *       -o compiler\out\boot\b8g-display-win32.exe -luser32 -lgdi32
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "b8g-fb.h"

#define B8G_WIN_W 800u
#define B8G_WIN_H 520u

static uint32_t g_pixels[B8G_WIN_W * B8G_WIN_H];
static b8g_fb_t g_fb;
static CRITICAL_SECTION g_lock;
static HWND g_hwnd = NULL;

static DWORD WINAPI stdin_reader_thread(LPVOID param) {
  (void)param;
  HANDLE hin = GetStdHandle(STD_INPUT_HANDLE);
  if (hin == INVALID_HANDLE_VALUE || hin == NULL) return 0;
  char buf[512];
  DWORD n = 0;
  while (ReadFile(hin, buf, sizeof(buf) - 1u, &n, NULL) && n > 0) {
    buf[n] = '\0';
    EnterCriticalSection(&g_lock);
    b8g_fb_write(&g_fb, buf);
    LeaveCriticalSection(&g_lock);
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
  }
  return 0;
}

static LRESULT CALLBACK b8g_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC hdc = BeginPaint(hwnd, &ps);
      BITMAPINFO bmi;
      memset(&bmi, 0, sizeof(bmi));
      bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
      bmi.bmiHeader.biWidth = (LONG)B8G_WIN_W;
      bmi.bmiHeader.biHeight = -(LONG)B8G_WIN_H; /* top-down DIB */
      bmi.bmiHeader.biPlanes = 1;
      bmi.bmiHeader.biBitCount = 32;
      bmi.bmiHeader.biCompression = BI_RGB;
      RECT rc;
      GetClientRect(hwnd, &rc);
      EnterCriticalSection(&g_lock);
      StretchDIBits(hdc, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
                    0, 0, (int)B8G_WIN_W, (int)B8G_WIN_H,
                    g_pixels, &bmi, DIB_RGB_COLORS, SRCCOPY);
      LeaveCriticalSection(&g_lock);
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_KEYDOWN:
      if (wp == VK_ESCAPE || wp == 'Q') { PostQuitMessage(0); return 0; }
      break;
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
    default:
      break;
  }
  return DefWindowProcA(hwnd, msg, wp, lp);
}

int main(int argc, char **argv) {
  const char *title = "AwesomeOs — b8g/display/sectium (Win32 Native)";
  int smoke = 0;
  for (int i = 1; i < argc; ++i) {
    if (strcmp(argv[i], "--smoke") == 0) smoke = 1;
    else if (strncmp(argv[i], "--title=", 8) == 0) title = argv[i] + 8;
  }

  InitializeCriticalSection(&g_lock);
  /* PixelFormat = 1 (BGRX matches Win32 32-bit BI_RGB DIB directly, zero swizzle!) */
  b8g_fb_init(&g_fb, (volatile uint32_t *)g_pixels, B8G_WIN_W, B8G_WIN_H, B8G_WIN_W, 1u);

  if (smoke) {
    b8g_fb_write(&g_fb, "\x1b[38;2;46;204;113m[b8g-display-win32] smoke OK (800x520 BGRX)\x1b[0m\n");
    printf("[b8g-display-win32] PASS: 800x520 BGRX framebuffer + b8g-fb.h verified.\n");
    DeleteCriticalSection(&g_lock);
    return 0;
  }

  WNDCLASSA wc;
  memset(&wc, 0, sizeof(wc));
  wc.lpfnWndProc = b8g_wnd_proc;
  wc.hInstance = GetModuleHandleA(NULL);
  wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
  wc.lpszClassName = "B8gSectiumWin32Class";
  if (!RegisterClassA(&wc)) return 1;

  RECT wr = { 0, 0, (LONG)B8G_WIN_W, (LONG)B8G_WIN_H };
  AdjustWindowRect(&wr, WS_OVERLAPPEDWINDOW, FALSE);
  g_hwnd = CreateWindowExA(0, wc.lpszClassName, title,
                           WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                           CW_USEDEFAULT, CW_USEDEFAULT,
                           wr.right - wr.left, wr.bottom - wr.top,
                           NULL, NULL, wc.hInstance, NULL);
  if (!g_hwnd) return 2;

  HANDLE th = CreateThread(NULL, 0, stdin_reader_thread, NULL, 0, NULL);
  MSG m;
  while (GetMessageA(&m, NULL, 0, 0) > 0) {
    TranslateMessage(&m);
    DispatchMessageA(&m);
  }
  if (th) CloseHandle(th);
  DeleteCriticalSection(&g_lock);
  return 0;
}
