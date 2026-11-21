#include "shiny/platform.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dwmapi.h>

void sc_platform_dark_frame(void* handle) {
    const auto window=static_cast<HWND>(handle);
    HIGHCONTRASTW high{sizeof(HIGHCONTRASTW),0,nullptr};
    if(!SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(high),&high,0)||(high.dwFlags&HCF_HIGHCONTRASTON)) return;
    // Older DWM versions ignore unsupported attributes and retain their native frame.
    constexpr DWORD immersive_dark=20,border_color=34,caption_color=35;
    const BOOL dark=TRUE; const COLORREF border=RGB(21,27,35),caption=RGB(18,24,32);
    DwmSetWindowAttribute(window,immersive_dark,&dark,sizeof(dark));
    DwmSetWindowAttribute(window,border_color,&border,sizeof(border));
    DwmSetWindowAttribute(window,caption_color,&caption,sizeof(caption));
}
void sc_platform_center_window(void* handle) {
    const auto window=static_cast<HWND>(handle);
    MONITORINFO monitor{}; monitor.cbSize=sizeof(monitor);
    RECT frame{};
    if(!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor)||!GetWindowRect(window,&frame)) return;
    const auto& area=monitor.rcWork;
    const int margin_x=(area.right-area.left)-(frame.right-frame.left);
    const int margin_y=(area.bottom-area.top)-(frame.bottom-frame.top);
    SetWindowPos(window,nullptr,area.left+(margin_x>0?margin_x/2:0),area.top+(margin_y>0?margin_y/2:0),
                 0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER);
}
#else
void sc_platform_dark_frame(void*) {}
void sc_platform_center_window(void*) {}
#endif
