#include "display_awake.hpp"

#include <windows.h>

namespace creatures1::platform {

namespace {

bool running_under_wine() {
    const HMODULE ntdll = ::GetModuleHandleA("ntdll.dll");
    return ntdll != nullptr &&
           ::GetProcAddress(ntdll, "wine_get_version") != nullptr;
}

} // namespace

void keep_display_awake(bool on) {
    static bool kept_awake = false;
    if (on == kept_awake) {
        return;
    }
    kept_awake = on;
    ::SetThreadExecutionState(
        on ? ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED
           : ES_CONTINUOUS);
    // Wine only remembers that state.  Its display drivers act on this
    // setting instead: on a Mac it is a request of this process to keep the
    // display on, under X11 it is the X server's screen saver.  On Windows it
    // is the user's own setting and would outlive the game, so not there.
    if (running_under_wine()) {
        ::SystemParametersInfoA(SPI_SETSCREENSAVEACTIVE, on ? FALSE : TRUE,
                                nullptr, 0);
    }
}

} // namespace creatures1::platform
