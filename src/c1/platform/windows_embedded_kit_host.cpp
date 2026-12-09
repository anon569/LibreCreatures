#include "windows_embedded_kit_host.hpp"
#include "windows_pipe_server_boundary.hpp"

#include <cstdio>

#include <array>
#include <string>

#include "../common/lab_trace.hpp"
#include "../common/logging.hpp"
#include "environment.hpp"
#include "windows_com_host.hpp"
#include "windows_pipe_dispatch_proxy.hpp"
#include "windows_shell.hpp"

namespace creatures1::platform {

bool WindowsEmbeddedKitHost::running_under_wine() const {
    // The recovered launcher branches on the same Wine probe the pipe server
    // uses: a wine_get_version export in ntdll.
    class Probe final : public WineVersionExportProbe {
    public:
        bool wine_get_version_is_available() const override {
            const HMODULE ntdll = GetModuleHandleA("ntdll.dll");
            return ntdll != nullptr &&
                   GetProcAddress(ntdll, "wine_get_version") != nullptr;
        }
    } probe;
    return WineEnvironment(probe).is_running_under_wine();
}

bool invoke_kit_communicate(
    COleDispatchDriver& driver,
    const creatures1::application::EmbeddedKitMessage& message) {
    // Parameter info "\x4c\x4c" is two VTS_PVARIANT, so both arguments travel
    // as VARIANT* and MFC marshals them as VT_VARIANT|VT_BYREF.  Passing the
    // two values as plain VTS_I4 looks equivalent but is not: a kit's dispatch
    // map declares "\x4c\x4c" too, and MFC will not coerce an I4 into it.
    VARIANT header;
    VARIANT payload;
    VariantInit(&header);
    VariantInit(&payload);
    header.vt = VT_I4;
    header.lVal = static_cast<long>(message.header);
    payload.vt = VT_I4;
    payload.lVal = static_cast<long>(message.payload);

    char line[96];
    std::snprintf(line, sizeof(line), "COMMUNICATE %08lx %08lx",
                  static_cast<unsigned long>(message.header),
                  static_cast<unsigned long>(message.payload));
    try {
        BOOL accepted = FALSE;
        driver.InvokeHelper(
            1, DISPATCH_METHOD, VT_BOOL, &accepted,
            reinterpret_cast<const BYTE*>(VTS_PVARIANT VTS_PVARIANT), &header,
            &payload);
        log_kit_traffic_line(std::string(line) +
                             (accepted != FALSE ? "  ->  TRUE" : "  ->  FALSE"));
        creatures1::common::lab_trace(
            creatures1::common::LabTrace::kits,
            "communicate header=%08lx payload=%08lx -> %s",
            static_cast<unsigned long>(message.header),
            static_cast<unsigned long>(message.payload),
            accepted != FALSE ? "true" : "false");
        return accepted != FALSE;
    } catch (CException* error) {
        char detail[512] = {};
        if (error != nullptr) {
            error->GetErrorMessage(detail, sizeof(detail));
            if (COleException* ole = dynamic_cast<COleException*>(error)) {
                char code[32];
                std::snprintf(code, sizeof(code), " (sc %08lx)",
                              static_cast<unsigned long>(ole->m_sc));
                strncat_s(detail, code, _TRUNCATE);
            }
            error->Delete();
        }
        log_kit_traffic_line(std::string(line) + "  ->  failed: " + detail);
        creatures1::common::lab_trace(
            creatures1::common::LabTrace::kits,
            "communicate header=%08lx payload=%08lx -> failed: %s",
            static_cast<unsigned long>(message.header),
            static_cast<unsigned long>(message.payload), detail);
        C1DebugConsoleDialog* console = active_debug_console();
        if (console != nullptr) {
            creatures1::common::debug_log(
                *console, 0x2000,
                "Embedded kit communication failed: %s\n",
                detail[0] == '\0' ? "MFC OLE exception" : detail);
        }
        return false;
    } catch (const std::exception& error) {
        C1DebugConsoleDialog* console = active_debug_console();
        if (console != nullptr) {
            creatures1::common::debug_log(
                *console, 0x2000,
                "Embedded kit communication failed: %s\n", error.what());
        }
        return false;
    } catch (...) {
        C1DebugConsoleDialog* console = active_debug_console();
        if (console != nullptr) {
            creatures1::common::debug_log(
                *console, 0x2000,
                "Embedded kit communication failed: unknown exception\n");
        }
        return false;
    }
}

bool WindowsEmbeddedKitHost::launch_via_native_com(std::size_t tool_index) {
    // Recovered ExecuteEmbeddedKitTool @ 004444e0, native branch: create the
    // dispatch from the registry ProgID, report the OLE exception on failure,
    // then send YOUR_ID_IS and treat a false result as a failed launch.  The
    // native branch builds that message inline rather than through 0042d860,
    // but builds it identically, so both branches send it the same way here.
    COleException exception;
    COleDispatchDriver& driver = frame_.embedded_kit_dispatch(tool_index);
    const std::string prog_id(
        frame_.embedded_kit_definitions()[tool_index].prog_id);

    if (!driver.CreateDispatch(prog_id.c_str(), &exception)) {
        // Not native: when Windows has no text for the failure code, MFC's
        // report says only "No error message is available", which leaves
        // the player (and a bug report) with nothing to go on.  Name the
        // kit and the code instead.
        char text[256] = {};
        if (!exception.GetErrorMessage(text, sizeof(text)) || text[0] == '\0') {
            char line[160];
            std::snprintf(line, sizeof(line),
                          "Could not start the kit %s (COM error 0x%08lX).",
                          prog_id.c_str(),
                          static_cast<unsigned long>(exception.m_sc));
            AfxMessageBox(line, MB_OK | MB_ICONEXCLAMATION, 0);
            return false;
        }
        if (exception.ReportError(0, 0) == 0) {
            AfxMessageBox("Can not communicate with application", MB_OK, 0);
        }
        return false;
    }

    ++frame_.active_embedded_tool_count();
    if (!creatures1::application::send_your_id_is_message(*this, tool_index)) {
        creatures1::application::shutdown_embedded_kit_tool(
            *this, tool_index, frame_.active_embedded_tool_count());
        return false;
    }
    invalidate_toolbar();
    return true;
}

bool WindowsEmbeddedKitHost::launch_via_wine_proxy(std::size_t tool_index) {
    // LibreCreatures deviation.  Recovered ExecuteEmbeddedKitTool @ 004444e0's
    // Wine branch went through the Community Edition's OLEKitProxy.dll,
    // which loads itself into the kit to stand in for the COM activation
    // Wine cannot do between processes, and carries Communicate and the
    // macro conversation over two named pipes instead (kit-protocol/
    // olekitproxy.md has the detail).  A LibreCreatures kit speaks both
    // pipes itself (c1kitlib's kit_server_pipe.cpp and
    // sfc_ole_pipe_transport.cpp), so it only needs starting, plainly, with
    // the same command line OLEKitProxy built for it.
    WindowsComLocalServer com_resolver;
    std::string kit_executable_path;
    if (!creatures1::platform::resolve_com_progid_local_server_path(
            com_resolver,
            frame_.embedded_kit_definitions()[tool_index].prog_id,
            kit_executable_path)) {
        AfxMessageBox("Cannot find executable path for kit.", MB_OK, 0);
        return false;
    }

    const std::string kit_prog_id(
        frame_.embedded_kit_definitions()[tool_index].prog_id);
    std::string command_line = "\"" + kit_executable_path + "\" /Embedding /ToolID=" +
                               std::to_string(tool_index) + " /ProgID=" + kit_prog_id;
    std::string working_directory = kit_executable_path;
    const std::size_t last_separator = working_directory.find_last_of('\\');
    working_directory = last_separator == std::string::npos
                            ? std::string()
                            : working_directory.substr(0, last_separator + 1);

    STARTUPINFOA startup_info{};
    startup_info.cb = sizeof(startup_info);
    PROCESS_INFORMATION process_info{};
    // Let the kit take the foreground, or Windows opens it behind the game.
    ::AllowSetForegroundWindow(ASFW_ANY);
    const BOOL created = CreateProcessA(
        nullptr, command_line.data(), nullptr, nullptr, FALSE, 0, nullptr,
        working_directory.empty() ? nullptr : working_directory.c_str(),
        &startup_info, &process_info);
    if (created == FALSE) {
        AfxMessageBox("Failed to launch kit. Please check the Wine debug log "
                      "for details.", MB_OK, 0);
        return false;
    }
    CloseHandle(process_info.hThread);

    // The proxy is handed to MFC with ownership, so its initial reference is
    // the one AttachDispatch takes.
    auto* proxy = new WindowsPipeDispatchProxy(tool_index);
    frame_.embedded_kit_dispatch(tool_index).AttachDispatch(proxy, TRUE);
    frame_.embedded_kit_process_handle(tool_index) =
        reinterpret_cast<std::uintptr_t>(process_info.hProcess);
    ++frame_.active_embedded_tool_count();

    if (!creatures1::application::send_your_id_is_message(*this, tool_index)) {
        creatures1::application::shutdown_embedded_kit_tool(
            *this, tool_index, frame_.active_embedded_tool_count());
        AfxMessageBox("Failed to communicate with kit after launch.", MB_OK, 0);
        return false;
    }

    invalidate_toolbar();
    return true;
}

namespace {

// What the window search looks for: the kit's process id, or, when the game
// did not start the process itself (COM did), the kit's executable path.
struct KitWindowSearch {
    DWORD process_id = 0;
    const char* executable_path = nullptr;
    HWND found = nullptr;
};

using GetModuleFileNameExAFn = DWORD(WINAPI*)(HANDLE, HMODULE, LPSTR, DWORD);

GetModuleFileNameExAFn module_file_name_function() {
    // 10.4 loads psapi.dll on first use, as here.
    static const GetModuleFileNameExAFn function = [] {
        const HMODULE psapi = LoadLibraryA("psapi.dll");
        return psapi == nullptr
                   ? nullptr
                   : reinterpret_cast<GetModuleFileNameExAFn>(
                         GetProcAddress(psapi, "GetModuleFileNameExA"));
    }();
    return function;
}

// The EnumWindows callback of CE 10.4 (@004447f0): the first visible
// top-level window whose process is the kit's.
BOOL CALLBACK find_kit_window(HWND window, LPARAM parameter) {
    auto& search = *reinterpret_cast<KitWindowSearch*>(parameter);
    if (!IsWindowVisible(window)) {
        return TRUE;
    }
    DWORD window_process = 0;
    GetWindowThreadProcessId(window, &window_process);
    bool matches = false;
    if (search.process_id != 0) {
        matches = window_process == search.process_id;
    } else if (const GetModuleFileNameExAFn module_file_name =
                   module_file_name_function()) {
        if (HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ,
                                         FALSE, window_process)) {
            std::array<char, MAX_PATH> path{};
            const DWORD length = module_file_name(process, nullptr, path.data(),
                                                  static_cast<DWORD>(path.size()));
            CloseHandle(process);
            // Not native: the registry and the module name may differ in
            // case, so the paths compare without it.
            matches = length - 1u < MAX_PATH - 1u &&
                      _stricmp(path.data(), search.executable_path) == 0;
        }
    }
    if (!matches) {
        return TRUE;
    }
    search.found = window;
    return FALSE;
}

} // namespace

void WindowsEmbeddedKitHost::bring_kit_window_to_front(std::size_t tool_index) {
    // Ported from Creatures 1 Community Edition 10.4 by lisdude (@004449b0,
    // called at the end of ExecuteEmbeddedKitTool): tell the kit (identity
    // code 2), find its top-level window -- by the process the game launched
    // (Wine), else by the executable its ProgID names (COM on Windows) --
    // and put it on top and in the foreground.
    if (!has_dispatch(tool_index)) {
        return;
    }
    send_kit_message(
        tool_index,
        {creatures1::application::embedded_kit_message_header(
             creatures1::application::EmbeddedKitMessageKind::data,
             creatures1::application::kEmbeddedKitRaiseCode),
         0});
    KitWindowSearch search;
    std::string kit_executable_path;
    const auto process =
        reinterpret_cast<HANDLE>(frame_.embedded_kit_process_handle(tool_index));
    if (process != nullptr) {
        search.process_id = GetProcessId(process);
        if (search.process_id == 0) {
            return;
        }
    } else {
        WindowsComLocalServer com_resolver;
        if (!creatures1::platform::resolve_com_progid_local_server_path(
                com_resolver, frame_.embedded_kit_definitions()[tool_index].prog_id,
                kit_executable_path)) {
            return;
        }
        search.executable_path = kit_executable_path.c_str();
    }
    EnumWindows(find_kit_window, reinterpret_cast<LPARAM>(&search));
    creatures1::common::lab_trace(creatures1::common::LabTrace::kits,
                                  "raise slot=%u window=%s",
                                  static_cast<unsigned>(tool_index),
                                  search.found != nullptr ? "found" : "not found");
    if (search.found != nullptr) {
        SetWindowPos(search.found, HWND_TOP, 0, 0, 0, 0,
                     SWP_NOSIZE | SWP_NOMOVE | SWP_ASYNCWINDOWPOS);
        SetForegroundWindow(search.found);
    }
}

bool WindowsEmbeddedKitHost::send_kit_message(
    std::size_t tool_index,
    const creatures1::application::EmbeddedKitMessage& message) {
    return invoke_kit_communicate(frame_.embedded_kit_dispatch(tool_index),
                                  message);
}

bool WindowsEmbeddedKitHost::has_dispatch(std::size_t tool_index) const {
    return const_cast<C1MainFrame&>(frame_)
               .embedded_kit_dispatch(tool_index)
               .m_lpDispatch != nullptr;
}

void WindowsEmbeddedKitHost::release_dispatch(std::size_t tool_index) {
    frame_.embedded_kit_dispatch(tool_index).ReleaseDispatch();
}

creatures1::application::EmbeddedKitProcessHandle
WindowsEmbeddedKitHost::take_process_handle(std::size_t tool_index) {
    std::uintptr_t& slot = frame_.embedded_kit_process_handle(tool_index);
    const std::uintptr_t handle = slot;
    slot = 0;
    return handle;
}

bool WindowsEmbeddedKitHost::query_process_exit_code(
    creatures1::application::EmbeddedKitProcessHandle handle,
    std::uint32_t& exit_code) const {
    DWORD code = 0;
    if (handle == 0 ||
        GetExitCodeProcess(reinterpret_cast<HANDLE>(handle), &code) == FALSE) {
        return false;
    }
    exit_code = static_cast<std::uint32_t>(code);
    return true;
}

void WindowsEmbeddedKitHost::terminate_process(
    creatures1::application::EmbeddedKitProcessHandle handle) {
    if (handle != 0) {
        TerminateProcess(reinterpret_cast<HANDLE>(handle), 0);
    }
}

void WindowsEmbeddedKitHost::close_process_handle(
    creatures1::application::EmbeddedKitProcessHandle handle) {
    if (handle != 0) {
        CloseHandle(reinterpret_cast<HANDLE>(handle));
    }
}

void WindowsEmbeddedKitHost::invalidate_toolbar() {
    frame_.invalidate_main_toolbar();
}

bool WindowsEmbeddedKitHost::diagnostics_enabled() const { return false; }

void WindowsEmbeddedKitHost::log_dispatch_release(std::size_t tool_index,
                                                  int active_tool_count) {
    char buffer[128]{};
    wsprintfA(buffer, "ToolQuit: Released dispatch for tool %d (ActiveTools=%d)\n",
              static_cast<int>(tool_index), active_tool_count);
    OutputDebugStringA(buffer);
}

void WindowsEmbeddedKitHost::log_process_termination(std::size_t tool_index) {
    char buffer[128]{};
    wsprintfA(buffer, "ToolQuit: Terminated process for tool %d\n",
              static_cast<int>(tool_index));
    OutputDebugStringA(buffer);
}

} // namespace creatures1::platform
