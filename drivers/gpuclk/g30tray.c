#define UNICODE
#define _UNICODE
#include <windows.h>
#include <winioctl.h>
#include <shellapi.h>
#include <stdio.h>
#include <wchar.h>
#include "g30gpu.h"

#define WM_TRAY   (WM_APP + 1)
#define ID_SPEED  100
#define ID_START  201
#define ID_RUN    202
#define ID_EXIT   203
#define KEYNAME   L"Software\\G30Tray"
#define RUNKEY    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"

static G30GPU_STATE    S;
static BOOL            Ok, Demo;
static NOTIFYICONDATAW N = { sizeof (N) };
static UINT            Taskbar;
static unsigned        DemoMhz = 320, WasLimited;

static DWORD GetVal (PCWSTR Name) { DWORD v = 0, n = sizeof (v); RegGetValueW (HKEY_CURRENT_USER, KEYNAME, Name, RRF_RT_REG_DWORD, NULL, &v, &n); return v; }
static void SetVal (PCWSTR Name, DWORD V)
{
  HKEY k;
  if (Demo || RegCreateKeyExW (HKEY_CURRENT_USER, KEYNAME, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL)) return;
  RegSetValueExW (k, Name, 0, REG_DWORD, (BYTE *)&V, sizeof (V));
  RegFlushKey (k);
  RegCloseKey (k);
}

static BOOL Io (DWORD Code, void *In, DWORD InLen, void *Out, DWORD OutLen)
{
  DWORD  n = 0;
  BOOL   r;
  HANDLE h = CreateFileW (L"\\\\.\\G30Gpu", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
  if (h == INVALID_HANDLE_VALUE) return FALSE;
  r = DeviceIoControl (h, Code, In, InLen, Out, OutLen, &n, NULL);
  CloseHandle (h);
  return r && (OutLen == 0 || n == OutLen);
}

static void Refresh (void)
{
  if (Demo) {
    static const unsigned m[] = { 320, 465, 600, 745, 820, 900 };
    memset (&S, 0, sizeof (S)); memcpy (S.Mhz, m, sizeof (m));
    S.Version = 1; S.Allowed = 0x1F; S.WantedMhz = S.CurrentMhz = DemoMhz; S.TempValid = 0xFFFF; S.Temp[15] = 473; S.Temp[8] = 521; Ok = TRUE;
    return;
  }
  Ok = Io (IOCTL_G30GPU_GET, NULL, 0, &S, sizeof (S)) && S.Version == G30GPU_VERSION;
}

static BOOL GpuTemp (int *T) { *T = S.Temp[G30GPU_SENSOR]; return Ok && (S.TempValid >> G30GPU_SENSOR & 1); }
static BOOL CpuTemp (int *T)
{
  int i; BOOL f = FALSE;
  for (i = 6; i <= 12; i++) if (Ok && (S.TempValid >> i & 1) && (!f || S.Temp[i] > *T)) { *T = S.Temp[i]; f = TRUE; }
  return f;
}
static int Round10 (int T) { return (T + (T < 0 ? -5 : 5)) / 10; }

static HICON MakeIcon (int Size, BOOL Valid, int Deg)
{
  BITMAPINFO bi = { { sizeof (BITMAPINFOHEADER), Size, -Size, 1, 32, BI_RGB } };
  DWORD     *px, col = !Valid ? 0x606060 : Deg >= 80 ? 0xC62828 : Deg >= 60 ? 0xC75B00 : 0x1B7F3B;
  HDC        dc = CreateCompatibleDC (NULL);
  HBITMAP    bm = CreateDIBSection (dc, &bi, DIB_RGB_COLORS, (void **)&px, NULL, 0), mask = CreateBitmap (Size, Size, 1, 1, NULL);
  HGDIOBJ    ob = SelectObject (dc, bm), of;
  WCHAR      t[8];
  HFONT      f;
  RECT       r = { 0, 0, Size, Size };
  ICONINFO   ii = { TRUE };
  HICON      ic;
  int        i;

  swprintf (t, 8, Valid ? L"%d" : L"--", Deg);
  f = CreateFontW (-(Size * (wcslen (t) > 2 ? 9 : 13) / 16), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
  of = SelectObject (dc, f);
  for (i = 0; i < Size * Size; i++) px[i] = col;
  SetBkMode (dc, TRANSPARENT); SetTextColor (dc, RGB (255, 255, 255));
  DrawTextW (dc, t, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP | DT_NOPREFIX);
  GdiFlush ();
  for (i = 0; i < Size * Size; i++) px[i] |= 0xFF000000;
  px[0] = px[Size - 1] = px[Size * (Size - 1)] = px[Size * Size - 1] = 0;
  SelectObject (dc, of); SelectObject (dc, ob);
  ii.hbmColor = bm; ii.hbmMask = mask;
  ic = CreateIconIndirect (&ii);
  DeleteObject (f); DeleteObject (bm); DeleteObject (mask); DeleteDC (dc);
  return ic;
}

static void Balloon (PCWSTR Text)
{
  if (Demo) return;
  N.uFlags |= NIF_INFO; N.dwInfoFlags = NIIF_WARNING;
  wcscpy_s (N.szInfoTitle, 64, L"GPU clock"); wcscpy_s (N.szInfo, 256, Text);
  Shell_NotifyIconW (NIM_MODIFY, &N);
  N.uFlags &= ~NIF_INFO;
}

static void InfoLine (WCHAR *B, size_t Len)
{
  int t;
  if (!Ok) swprintf (B, Len, L"GPU driver not running");
  else if (GpuTemp (&t)) swprintf (B, Len, L"GPU %u MHz, %d \u00B0C%s", S.CurrentMhz, Round10 (t), S.Limited ? L" (slowed by heat)" : L"");
  else swprintf (B, Len, L"GPU %u MHz, no temperature", S.CurrentMhz);
}

static void Show (HWND W, DWORD Msg)
{
  int   t = 0;
  BOOL  v;
  HICON old = N.hIcon;
  Refresh ();
  v = GpuTemp (&t);
  N.hWnd = W; N.uID = 1; N.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE | NIF_SHOWTIP; N.uCallbackMessage = WM_TRAY;
  N.hIcon = MakeIcon (GetSystemMetricsForDpi (SM_CXSMICON, GetDpiForSystem ()), v, Round10 (t));
  InfoLine (N.szTip, 128);
  if (!Shell_NotifyIconW (Msg, &N) && Msg == NIM_MODIFY && Shell_NotifyIconW (NIM_ADD, &N)) Shell_NotifyIconW (NIM_SETVERSION, &N);
  if (Msg == NIM_ADD) { N.uVersion = NOTIFYICON_VERSION_4; Shell_NotifyIconW (NIM_SETVERSION, &N); }
  if (old) DestroyIcon (old);
  if (Ok && S.Limited && !WasLimited) Balloon (L"The GPU is hot, so its clock was lowered. It goes back up when it cools down.");
  WasLimited = Ok && S.Limited;
}

static BOOL SetSpeed (unsigned Mhz)
{
  unsigned in = Mhz;
  if (Demo) { DemoMhz = Mhz; return TRUE; }
  if (Mhz > 320) SetVal (L"Pending", 1);
  if (!Io (IOCTL_G30GPU_SET, &in, sizeof (in), NULL, 0)) return FALSE;
  SetVal (L"Speed", Mhz);
  if (Mhz <= 320) SetVal (L"Pending", 0);
  return TRUE;
}

static BOOL RunOn (void) { return RegGetValueW (HKEY_CURRENT_USER, RUNKEY, L"G30Tray", RRF_RT_REG_SZ, NULL, NULL, NULL) == 0; }
static void RunToggle (void)
{
  WCHAR p[MAX_PATH + 2] = L"\"";
  if (Demo) return;
  if (RunOn ()) { RegDeleteKeyValueW (HKEY_CURRENT_USER, RUNKEY, L"G30Tray"); return; }
  GetModuleFileNameW (NULL, p + 1, MAX_PATH);
  wcscat_s (p, MAX_PATH + 2, L"\"");
  RegSetKeyValueW (HKEY_CURRENT_USER, RUNKEY, L"G30Tray", REG_SZ, p, (DWORD)(wcslen (p) + 1) * 2);
}

static HMENU BuildMenu (void)
{
  HMENU m = CreatePopupMenu ();
  WCHAR b[96];
  int   i, t;
  InfoLine (b, 96);
  AppendMenuW (m, MF_STRING | MF_DISABLED, 1, b);
  if (CpuTemp (&t)) { swprintf (b, 96, L"CPU %d \u00B0C", Round10 (t)); AppendMenuW (m, MF_STRING | MF_DISABLED, 2, b); }
  if (Ok && S.LastError) { swprintf (b, 96, L"Last change failed (code %u)", S.LastError); AppendMenuW (m, MF_STRING | MF_DISABLED, 3, b); }
  AppendMenuW (m, MF_SEPARATOR, 0, NULL);
  if (Ok) {
    for (i = 0; i < G30GPU_LEVELS; i++) {
      BOOL can = S.Allowed >> i & 1;
      swprintf (b, 96, L"%u MHz%s", S.Mhz[i], !can ? L" (not for this chip)" : i == 0 ? L" (normal)" : L"");
      AppendMenuW (m, MF_STRING | (can ? 0 : MF_GRAYED), ID_SPEED + i, b);
      if (S.Mhz[i] == S.WantedMhz) CheckMenuRadioItem (m, ID_SPEED + i, ID_SPEED + i, ID_SPEED + i, MF_BYCOMMAND);
    }
    AppendMenuW (m, MF_SEPARATOR, 0, NULL);
  }
  AppendMenuW (m, MF_STRING | (GetVal (L"Restore") ? MF_CHECKED : 0), ID_START, L"Use this speed at startup");
  AppendMenuW (m, MF_STRING | (RunOn () ? MF_CHECKED : 0), ID_RUN, L"Start with Windows");
  AppendMenuW (m, MF_SEPARATOR, 0, NULL);
  AppendMenuW (m, MF_STRING, ID_EXIT, L"Exit");
  return m;
}

static void Menu (HWND W, int X, int Y)
{
  HMENU m;
  int   c;
  Show (W, NIM_MODIFY);
  m = BuildMenu ();
  SetForegroundWindow (W);
  c = TrackPopupMenu (m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, X, Y, 0, W, NULL);
  PostMessageW (W, WM_NULL, 0, 0);
  DestroyMenu (m);
  if (c >= ID_SPEED && c < ID_SPEED + G30GPU_LEVELS) {
    if (!SetSpeed (S.Mhz[c - ID_SPEED])) Balloon (L"The clock could not be changed. The GPU stays on its safe speed.");
    Show (W, NIM_MODIFY);
  } else if (c == ID_START) SetVal (L"Restore", !GetVal (L"Restore"));
  else if (c == ID_RUN) RunToggle ();
  else if (c == ID_EXIT) DestroyWindow (W);
}

static LRESULT CALLBACK Proc (HWND W, UINT M, WPARAM w, LPARAM l)
{
  if (M == Taskbar && M) { Show (W, NIM_ADD); return 0; }
  switch (M) {
  case WM_CREATE:   Show (W, NIM_ADD); SetTimer (W, 1, 2000, NULL); return 0;
  case WM_TIMER:    Show (W, NIM_MODIFY); return 0;
  case WM_TRAY:     if (LOWORD (l) == WM_CONTEXTMENU || LOWORD (l) == NIN_SELECT || LOWORD (l) == NIN_KEYSELECT) Menu (W, (short)LOWORD (w), (short)HIWORD (w)); return 0;
  case WM_ENDSESSION: if (w) SetVal (L"Pending", 0); return 0;
  case WM_DESTROY:  SetVal (L"Pending", 0); Shell_NotifyIconW (NIM_DELETE, &N); PostQuitMessage (0); return 0;
  }
  return DefWindowProcW (W, M, w, l);
}

static void Dump (PCWSTR File)
{
  static const int size[] = { 16, 24, 32, 48 }, deg[] = { 47, 71, 88, 104 };
  BITMAPINFO       bi = { { sizeof (BITMAPINFOHEADER), 256, -224, 1, 32, BI_RGB } };
  BITMAPFILEHEADER fh = { 0x4D42, sizeof (fh) + sizeof (BITMAPINFOHEADER) + 256 * 224 * 4, 0, 0, sizeof (fh) + sizeof (BITMAPINFOHEADER) };
  DWORD *px; HDC dc = CreateCompatibleDC (NULL); HBITMAP b = CreateDIBSection (dc, &bi, 0, (void **)&px, NULL, 0); FILE *f; WCHAR t[MAX_PATH], s[96]; HMENU m; int i, j;
  SelectObject (dc, b);
  for (i = 0; i < 256 * 224; i++) px[i] = 0x202020;
  for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) DrawIconEx (dc, 8 + j * 60, 8 + i * 54, MakeIcon (size[i], j != 3 || i, deg[j]), size[i], size[i], 0, NULL, DI_NORMAL);
  GdiFlush ();
  if (_wfopen_s (&f, File, L"wb") == 0) { fwrite (&fh, sizeof (fh), 1, f); fwrite (&bi.bmiHeader, sizeof (bi.bmiHeader), 1, f); fwrite (px, 4, 256 * 224, f); fclose (f); }
  swprintf (t, MAX_PATH, L"%s.txt", File);
  Refresh (); m = BuildMenu ();
  if (_wfopen_s (&f, t, L"w, ccs=UTF-8") == 0) {
    for (i = 0; i < GetMenuItemCount (m); i++) { UINT st = GetMenuState (m, i, MF_BYPOSITION); s[0] = 0; GetMenuStringW (m, i, s, 96, MF_BYPOSITION); fwprintf (f, L"%c%c %s\n", st & MF_CHECKED ? L'*' : L' ', st & (MF_GRAYED | MF_DISABLED) ? L'-' : L' ', s); }
    fclose (f);
  }
}

static int State (PCWSTR File)
{
  FILE *f; int i; SYSTEMTIME st;
  Refresh (); GetLocalTime (&st);
  if (_wfopen_s (&f, File, L"a, ccs=UTF-8")) return 2;
  fwprintf (f, L"== %04u-%02u-%02u %02u:%02u:%02u\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
  if (!Ok) fwprintf (f, L"driver not reachable\n");
  else {
    fwprintf (f, L"wanted %u MHz, running %u MHz, limited %u, speed bin %u, allowed 0x%02X, switches %u, last error %u\n", S.WantedMhz, S.CurrentMhz, S.Limited, S.SpeedBin, S.Allowed, S.Switches, S.LastError);
    fwprintf (f, L"rcg %08X pll0 %08X pll1 %08X\nsensors", S.Rcg, S.Pll0Mode, S.Pll1Mode);
    for (i = 0; i < G30GPU_SENSORS; i++) if (S.TempValid >> i & 1) fwprintf (f, L" %d:%d.%d", i, S.Temp[i] / 10, abs (S.Temp[i] % 10)); else fwprintf (f, L" %d:-", i);
    fwprintf (f, L"\n");
  }
  fclose (f);
  return Ok ? 0 : 1;
}

int WINAPI wWinMain (HINSTANCE I, HINSTANCE P, PWSTR Cmd, int Sw)
{
  WNDCLASSW c = { 0 };
  MSG       m;
  int       n;
  LPWSTR   *a = CommandLineToArgvW (GetCommandLineW (), &n);
  (void)P; (void)Cmd; (void)Sw;
  SetProcessDpiAwarenessContext (DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  Demo = n > 1 && !_wcsicmp (a[1], L"/demo");
  if (Demo && n > 3 && !_wcsicmp (a[2], L"/dump")) { Dump (a[3]); return 0; }
  if (n > 2 && !_wcsicmp (a[1], L"/state")) return State (a[2]);
  CreateMutexW (NULL, TRUE, L"Local\\G30Tray");
  if (GetLastError () == ERROR_ALREADY_EXISTS) return 0;
  Taskbar = RegisterWindowMessageW (L"TaskbarCreated");
  c.lpfnWndProc = Proc; c.hInstance = I; c.lpszClassName = L"G30Tray";
  RegisterClassW (&c);
  if (!CreateWindowExW (WS_EX_TOOLWINDOW, c.lpszClassName, L"G30 GPU", WS_POPUP, 0, 0, 0, 0, NULL, NULL, I, NULL)) return 1;
  if (!Demo && Ok && GetVal (L"Restore") && GetVal (L"Speed") > 320) {
    if (GetVal (L"Pending")) { SetVal (L"Pending", 0); SetVal (L"Restore", 0); Balloon (L"Windows did not shut down normally last time, so the GPU starts at its normal speed."); }
    else if (S.WantedMhz == 320) SetSpeed (GetVal (L"Speed"));
  } else SetVal (L"Pending", Ok && S.WantedMhz > 320);
  while (GetMessageW (&m, NULL, 0, 0) > 0) { TranslateMessage (&m); DispatchMessageW (&m); }
  return 0;
}
