#include "WindowEffects.h"

#include <QWindow>

#ifdef _WIN32
#  include <windows.h>
#  include <dwmapi.h>
#endif

bool WindowEffects::apply(QObject *window, bool acrylic, bool dark)
{
#ifdef _WIN32
    auto *win = qobject_cast<QWindow *>(window);
    if (!win)
        return false;

    const HWND hwnd = reinterpret_cast<HWND>(win->winId());
    if (!hwnd)
        return false;

    constexpr DWORD kUseImmersiveDarkMode = 20; // DWMWA_USE_IMMERSIVE_DARK_MODE
    constexpr DWORD kWindowCornerPreference = 33; // DWMWA_WINDOW_CORNER_PREFERENCE
    constexpr DWORD kSystemBackdropType = 38;     // DWMWA_SYSTEMBACKDROP_TYPE

    const BOOL darkMode = dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, kUseImmersiveDarkMode, &darkMode, sizeof(darkMode));

    const int cornerRound = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, kWindowCornerPreference, &cornerRound, sizeof(cornerRound));

    if (acrylic) {
        const MARGINS margins{-1, -1, -1, -1};
        DwmExtendFrameIntoClientArea(hwnd, &margins);
        const int backdrop = 3; // DWMSBT_TRANSIENTWINDOW (Acrylic)
        const HRESULT hr = DwmSetWindowAttribute(hwnd, kSystemBackdropType, &backdrop, sizeof(backdrop));
        return SUCCEEDED(hr);
    }

    const MARGINS none{0, 0, 0, 0};
    DwmExtendFrameIntoClientArea(hwnd, &none);
    const int backdropNone = 1; // DWMSBT_NONE
    DwmSetWindowAttribute(hwnd, kSystemBackdropType, &backdropNone, sizeof(backdropNone));
    return false;
#else
    Q_UNUSED(window)
    Q_UNUSED(acrylic)
    Q_UNUSED(dark)
    return false;
#endif
}
