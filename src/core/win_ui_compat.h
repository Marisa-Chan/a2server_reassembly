#pragma once

// Cross-platform Win32 UI/message/virtual-key compatibility types and constants.
// On Windows this simply includes the real Win32 headers; on POSIX/Linux it
// defines the subset of Win32 message/key/geometry constants used by the SDL3
// event pump, MainWindow, VisualObject UI screens, and hotkeys.

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
#include <windowsx.h>

#else

#include <cstdint>
#include "core/platform_compat.h"
#include "core/socket_compat.h"

#ifndef FALSE
#define FALSE 0
#endif
#ifndef TRUE
#define TRUE 1
#endif
#ifndef MAX_PATH
#define MAX_PATH 260
#endif

using BOOL = int;
using BYTE = uint8_t;
using WORD = uint16_t;
using DWORD = uint32_t;
using UINT = unsigned int;
using LONG = int32_t;
using ULONG = uint32_t;
using COLORREF = uint32_t;
using WPARAM = uintptr_t;
using LPARAM = intptr_t;
using LRESULT = intptr_t;

using LPCSTR = const char*;
using LPSTR = char*;
using LPCTSTR = const char*;
using LPTSTR = char*;
using LPVOID = void*;
using LPCVOID = const void*;

using HANDLE = void*;
using HWND = void*;
using HINSTANCE = void*;
using HMODULE = void*;
using HMENU = void*;
using HICON = void*;
using HCURSOR = void*;
using HDC = void*;
using HBITMAP = void*;
using HFONT = void*;
using HBRUSH = void*;

struct POINT {
    int32_t x;
    int32_t y;
};
using LPPOINT = POINT*;

struct SIZE {
    int32_t cx;
    int32_t cy;
};
using LPSIZE = SIZE*;

struct RECT {
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;
};
using LPRECT = RECT*;
using LPCRECT = const RECT*;

struct RGBQUAD {
    uint8_t rgbBlue;
    uint8_t rgbGreen;
    uint8_t rgbRed;
    uint8_t rgbReserved;
};
static_assert(sizeof(RGBQUAD) == 4, "RGBQUAD must be 4 bytes");

#pragma pack(push, 2)
struct BITMAPFILEHEADER {
    uint16_t bfType;
    uint32_t bfSize;
    uint16_t bfReserved1;
    uint16_t bfReserved2;
    uint32_t bfOffBits;
};
#pragma pack(pop)
static_assert(sizeof(BITMAPFILEHEADER) == 14, "BITMAPFILEHEADER must be 14 bytes");

struct BITMAPINFOHEADER {
    uint32_t biSize;
    int32_t  biWidth;
    int32_t  biHeight;
    uint16_t biPlanes;
    uint16_t biBitCount;
    uint32_t biCompression;
    uint32_t biSizeImage;
    int32_t  biXPelsPerMeter;
    int32_t  biYPelsPerMeter;
    uint32_t biClrUsed;
    uint32_t biClrImportant;
};
static_assert(sizeof(BITMAPINFOHEADER) == 40, "BITMAPINFOHEADER must be 40 bytes");

#ifndef LOWORD
#define LOWORD(l) ((uint16_t)(((uintptr_t)(l)) & 0xFFFFu))
#endif
#ifndef HIWORD
#define HIWORD(l) ((uint16_t)((((uintptr_t)(l)) >> 16) & 0xFFFFu))
#endif
#ifndef LOBYTE
#define LOBYTE(w) ((uint8_t)(((uintptr_t)(w)) & 0xFFu))
#endif
#ifndef HIBYTE
#define HIBYTE(w) ((uint8_t)((((uintptr_t)(w)) >> 8) & 0xFFu))
#endif
#ifndef MAKEWORD
#define MAKEWORD(a, b) ((uint16_t)(((uint8_t)(((uintptr_t)(a)) & 0xFFu)) | ((uint16_t)((uint8_t)(((uintptr_t)(b)) & 0xFFu))) << 8))
#endif
#ifndef MAKELONG
#define MAKELONG(a, b) ((int32_t)(((uint16_t)(((uintptr_t)(a)) & 0xFFFFu)) | ((uint32_t)((uint16_t)(((uintptr_t)(b)) & 0xFFFFu))) << 16))
#endif
#ifndef MAKELPARAM
#define MAKELPARAM(l, h) ((LPARAM)(uint32_t)MAKELONG(l, h))
#endif
#ifndef GET_X_LPARAM
#define GET_X_LPARAM(lp) ((int)(int16_t)LOWORD(lp))
#endif
#ifndef GET_Y_LPARAM
#define GET_Y_LPARAM(lp) ((int)(int16_t)HIWORD(lp))
#endif
#ifndef GET_WHEEL_DELTA_WPARAM
#define GET_WHEEL_DELTA_WPARAM(wp) ((int16_t)HIWORD(wp))
#endif
#ifndef RGB
#define RGB(r, g, b) ((COLORREF)(((uint8_t)(r) | ((uint16_t)((uint8_t)(g)) << 8)) | (((uint32_t)(uint8_t)(b)) << 16)))
#endif
#ifndef GetRValue
#define GetRValue(rgb) ((uint8_t)((rgb) & 0xFFu))
#endif
#ifndef GetGValue
#define GetGValue(rgb) ((uint8_t)(((rgb) >> 8) & 0xFFu))
#endif
#ifndef GetBValue
#define GetBValue(rgb) ((uint8_t)(((rgb) >> 16) & 0xFFu))
#endif

// Window messages
enum : uint32_t {
    WM_NULL            = 0x0000,
    WM_CREATE          = 0x0001,
    WM_DESTROY         = 0x0002,
    WM_MOVE            = 0x0003,
    WM_SIZE            = 0x0005,
    WM_ACTIVATE        = 0x0006,
    WM_SETFOCUS        = 0x0007,
    WM_KILLFOCUS       = 0x0008,
    WM_ENABLE          = 0x000A,
    WM_SETTEXT         = 0x000C,
    WM_PAINT           = 0x000F,
    WM_CLOSE           = 0x0010,
    WM_QUIT            = 0x0012,
    WM_ERASEBKGND      = 0x0014,
    WM_SHOWWINDOW      = 0x0018,
    WM_ACTIVATEAPP     = 0x001C,
    WM_SETCURSOR       = 0x0020,
    WM_MOUSEACTIVATE   = 0x0021,
    WM_GETMINMAXINFO   = 0x0024,
    WM_WINDOWPOSCHANGING = 0x0046,
    WM_WINDOWPOSCHANGED  = 0x0047,
    WM_NCCREATE        = 0x0081,
    WM_NCDESTROY       = 0x0082,
    WM_NCHITTEST       = 0x0084,
    WM_NCMOUSEMOVE     = 0x00A0,
    WM_KEYDOWN         = 0x0100,
    WM_KEYUP           = 0x0101,
    WM_CHAR            = 0x0102,
    WM_DEADCHAR        = 0x0103,
    WM_SYSKEYDOWN      = 0x0104,
    WM_SYSKEYUP        = 0x0105,
    WM_SYSCHAR         = 0x0106,
    WM_COMMAND         = 0x0111,
    WM_SYSCOMMAND      = 0x0112,
    WM_TIMER           = 0x0113,
    WM_HSCROLL         = 0x0114,
    WM_VSCROLL         = 0x0115,
    WM_MOUSEMOVE       = 0x0200,
    WM_LBUTTONDOWN     = 0x0201,
    WM_LBUTTONUP       = 0x0202,
    WM_LBUTTONDBLCLK   = 0x0203,
    WM_RBUTTONDOWN     = 0x0204,
    WM_RBUTTONUP       = 0x0205,
    WM_RBUTTONDBLCLK   = 0x0206,
    WM_MBUTTONDOWN     = 0x0207,
    WM_MBUTTONUP       = 0x0208,
    WM_MBUTTONDBLCLK   = 0x0209,
    WM_MOUSEWHEEL      = 0x020A,
    WM_CAPTURECHANGED  = 0x0215,
    WM_ENTERSIZEMOVE   = 0x0231,
    WM_EXITSIZEMOVE    = 0x0232,
    WM_USER            = 0x0400,
    WM_APP             = 0x8000,
};

// Mouse key state masks (wParam)
enum : uint32_t {
    MK_LBUTTON  = 0x0001,
    MK_RBUTTON  = 0x0002,
    MK_SHIFT    = 0x0004,
    MK_CONTROL  = 0x0008,
    MK_MBUTTON  = 0x0010,
};

// MessageBox flags and return IDs
enum : uint32_t {
    MB_OK               = 0x00000000,
    MB_OKCANCEL         = 0x00000001,
    MB_ABORTRETRYIGNORE = 0x00000002,
    MB_YESNOCANCEL      = 0x00000003,
    MB_YESNO            = 0x00000004,
    MB_RETRYCANCEL      = 0x00000005,
    MB_ICONHAND         = 0x00000010,
    MB_ICONERROR        = 0x00000010,
    MB_ICONSTOP         = 0x00000010,
    MB_ICONQUESTION     = 0x00000020,
    MB_ICONEXCLAMATION  = 0x00000030,
    MB_ICONWARNING      = 0x00000030,
    MB_ICONASTERISK     = 0x00000040,
    MB_ICONINFORMATION  = 0x00000040,
    IDOK                = 1,
    IDCANCEL            = 2,
    IDABORT             = 3,
    IDRETRY             = 4,
    IDIGNORE            = 5,
    IDYES               = 6,
    IDNO                = 7,
};

// ShowWindow / Activate / SysCommand constants
enum : uint32_t {
    SW_HIDE        = 0,
    SW_SHOWNORMAL  = 1,
    SW_SHOWMINIMIZED = 2,
    SW_SHOWMAXIMIZED = 3,
    SW_SHOW        = 5,
    SW_MINIMIZE    = 6,
    SW_RESTORE     = 9,
    SW_SHOWDEFAULT = 10,

    WA_INACTIVE    = 0,
    WA_ACTIVE      = 1,
    WA_CLICKACTIVE = 2,

    SC_KEYMENU     = 0xF100,
    SC_SCREENSAVE  = 0xF140,
    SC_MONITORPOWER = 0xF170,

    HTCLIENT       = 1,
};

// Virtual-key codes
enum : uint32_t {
    VK_LBUTTON   = 0x01,
    VK_RBUTTON   = 0x02,
    VK_CANCEL    = 0x03,
    VK_MBUTTON   = 0x04,
    VK_BACK      = 0x08,
    VK_TAB       = 0x09,
    VK_CLEAR     = 0x0C,
    VK_RETURN    = 0x0D,
    VK_SHIFT     = 0x10,
    VK_CONTROL   = 0x11,
    VK_MENU      = 0x12,
    VK_PAUSE     = 0x13,
    VK_CAPITAL   = 0x14,
    VK_ESCAPE    = 0x1B,
    VK_SPACE     = 0x20,
    VK_PRIOR     = 0x21,
    VK_NEXT      = 0x22,
    VK_END       = 0x23,
    VK_HOME      = 0x24,
    VK_LEFT      = 0x25,
    VK_UP        = 0x26,
    VK_RIGHT     = 0x27,
    VK_DOWN      = 0x28,
    VK_SELECT    = 0x29,
    VK_PRINT     = 0x2A,
    VK_EXECUTE   = 0x2B,
    VK_SNAPSHOT  = 0x2C,
    VK_INSERT    = 0x2D,
    VK_DELETE    = 0x2E,
    VK_HELP      = 0x2F,
    VK_LWIN      = 0x5B,
    VK_RWIN      = 0x5C,
    VK_APPS      = 0x5D,
    VK_NUMPAD0   = 0x60,
    VK_NUMPAD1   = 0x61,
    VK_NUMPAD2   = 0x62,
    VK_NUMPAD3   = 0x63,
    VK_NUMPAD4   = 0x64,
    VK_NUMPAD5   = 0x65,
    VK_NUMPAD6   = 0x66,
    VK_NUMPAD7   = 0x67,
    VK_NUMPAD8   = 0x68,
    VK_NUMPAD9   = 0x69,
    VK_MULTIPLY  = 0x6A,
    VK_ADD       = 0x6B,
    VK_SEPARATOR = 0x6C,
    VK_SUBTRACT  = 0x6D,
    VK_DECIMAL   = 0x6E,
    VK_DIVIDE    = 0x6F,
    VK_F1        = 0x70,
    VK_F2        = 0x71,
    VK_F3        = 0x72,
    VK_F4        = 0x73,
    VK_F5        = 0x74,
    VK_F6        = 0x75,
    VK_F7        = 0x76,
    VK_F8        = 0x77,
    VK_F9        = 0x78,
    VK_F10       = 0x79,
    VK_F11       = 0x7A,
    VK_F12       = 0x7B,
    VK_F13       = 0x7C,
    VK_F14       = 0x7D,
    VK_F15       = 0x7E,
    VK_F16       = 0x7F,
    VK_F17       = 0x80,
    VK_F18       = 0x81,
    VK_F19       = 0x82,
    VK_F20       = 0x83,
    VK_F21       = 0x84,
    VK_F22       = 0x85,
    VK_F23       = 0x86,
    VK_F24       = 0x87,
    VK_NUMLOCK   = 0x90,
    VK_SCROLL    = 0x91,
    VK_LSHIFT    = 0xA0,
    VK_RSHIFT    = 0xA1,
    VK_LCONTROL  = 0xA2,
    VK_RCONTROL  = 0xA3,
    VK_LMENU     = 0xA4,
    VK_RMENU     = 0xA5,
    VK_OEM_1     = 0xBA,
    VK_OEM_PLUS  = 0xBB,
    VK_OEM_COMMA = 0xBC,
    VK_OEM_MINUS = 0xBD,
    VK_OEM_PERIOD = 0xBE,
    VK_OEM_2     = 0xBF,
    VK_OEM_3     = 0xC0,
    VK_OEM_4     = 0xDB,
    VK_OEM_5     = 0xDC,
    VK_OEM_6     = 0xDD,
    VK_OEM_7     = 0xDE,
    VK_OEM_8     = 0xDF,
    VK_OEM_102   = 0xE2,
};

#define CORE_WIN_UI_COMPAT_DEFINED 1

#endif // _WIN32
