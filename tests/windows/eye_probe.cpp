// How a captioned popup, as the Creature's view is, takes a new size with
// SDL drawing in it, and with SDL letting go of it for the resize.
#include <windows.h>

#include <SDL3/SDL.h>

#include <cstdio>
#include <initializer_list>

namespace {

void pump(int milliseconds) {
    const DWORD end = ::GetTickCount() + static_cast<DWORD>(milliseconds);
    MSG message;
    do {
        while (::PeekMessage(&message, nullptr, 0, 0, PM_REMOVE)) {
            ::TranslateMessage(&message);
            ::DispatchMessage(&message);
        }
        ::Sleep(5);
    } while (static_cast<LONG>(end - ::GetTickCount()) > 0);
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    return ::DefWindowProc(window, message, w, l);
}

void resize(HWND view, int width, int height) {
    RECT frame{0, 0, width, height};
    ::AdjustWindowRectEx(&frame,
                         static_cast<DWORD>(::GetWindowLong(view, GWL_STYLE)),
                         FALSE,
                         static_cast<DWORD>(::GetWindowLong(view, GWL_EXSTYLE)));
    RECT now{};
    ::GetWindowRect(view, &now);
    ::MoveWindow(view, now.left, now.top, frame.right - frame.left,
                 frame.bottom - frame.top, TRUE);
}

struct Sdl {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;

    void start(HWND view) {
        const SDL_PropertiesID properties = SDL_CreateProperties();
        SDL_SetPointerProperty(properties,
                               SDL_PROP_WINDOW_CREATE_WIN32_HWND_POINTER, view);
        window = SDL_CreateWindowWithProperties(properties);
        SDL_DestroyProperties(properties);
        renderer = window == nullptr ? nullptr
                                     : SDL_CreateRenderer(window, "software");
    }
    void draw() {
        SDL_SetRenderDrawColor(renderer, 0, 160, 0, 255);
        SDL_RenderClear(renderer);
        SDL_RenderPresent(renderer);
    }
    void stop() {
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        renderer = nullptr;
        window = nullptr;
    }
};

void report(const char* what, HWND main_window, HWND view, Sdl& sdl) {
    sdl.draw();
    pump(200);
    RECT client{};
    ::GetClientRect(view, &client);
    RECT window{};
    ::GetWindowRect(view, &window);
    POINT origin{0, 0};
    ::ClientToScreen(view, &origin);
    int width = 0;
    int height = 0;
    SDL_GetRenderOutputSize(sdl.renderer, &width, &height);
    const HDC dc = ::GetDC(view);
    const COLORREF last = ::GetPixel(dc, client.right - 1, client.bottom - 1);
    ::ReleaseDC(view, dc);
    const HWND active = ::GetActiveWindow();
    std::printf("%s: client %ld x %ld, caption and borders %ld, %ld, SDL %d x "
                "%d, last pixel %06lx, visible %d, active %s\n",
                what, client.right, client.bottom, origin.x - window.left,
                origin.y - window.top, width, height,
                static_cast<unsigned long>(last), ::IsWindowVisible(view),
                active == main_window ? "main" : active == view ? "view" : "none");
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::printf("SDL: %s\n", SDL_GetError());
        return 1;
    }
    WNDCLASS type{};
    type.lpfnWndProc = window_proc;
    type.hInstance = ::GetModuleHandle(nullptr);
    type.lpszClassName = TEXT("EyeProbe");
    ::RegisterClass(&type);
    const HWND main_window = ::CreateWindow(
        TEXT("EyeProbe"), TEXT("Main"), WS_OVERLAPPEDWINDOW | WS_VISIBLE, 300,
        300, 500, 300, nullptr, nullptr, type.hInstance, nullptr);
    const HWND view =
        ::CreateWindow(TEXT("EyeProbe"), TEXT("View"), 0x90c00000, 40, 40, 10,
                       10, main_window, nullptr, type.hInstance, nullptr);
    resize(view, 128, 96);
    Sdl sdl;
    sdl.start(view);
    report("opened at 128 x 96", main_window, view, sdl);
    ::SetActiveWindow(main_window);
    pump(200);

    resize(view, 256, 192);
    pump(200);
    report("256 x 192, SDL has the window", main_window, view, sdl);
    sdl.stop();
    resize(view, 128, 96);
    sdl.start(view);
    report("128 x 96, SDL let go of it", main_window, view, sdl);
    for (const int zoom : {2, 3, 1}) {
        sdl.stop();
        resize(view, 128 * zoom, 96 * zoom);
        sdl.start(view);
        char what[60];
        std::snprintf(what, sizeof(what), "%d x %d, SDL let go of it",
                      128 * zoom, 96 * zoom);
        report(what, main_window, view, sdl);
    }
    sdl.stop();
    return 0;
}
