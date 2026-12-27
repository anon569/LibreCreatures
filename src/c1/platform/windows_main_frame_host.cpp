#include "windows_embedded_kit_host.hpp"
#include "../common/compat.hpp"
#include "display_awake.hpp"
#include "windows_creature_transfer_host.hpp"
#include "windows_egg_transfer.hpp"
#include "../common/lab_trace.hpp"
#include "windows_macro_host.hpp"
#include "windows_creature_hosts.hpp"
#include "windows_shell.hpp"
#include "windows_com_host.hpp"
#include "windows_fixes_dialog.hpp"

#include <stdexcept>

namespace creatures1::platform {

// Owns a closed main frame between PostNcDestroy and the end of ExitInstance.
std::unique_ptr<C1MainFrame>& deferred_main_frame_release() {
    static std::unique_ptr<C1MainFrame> frame;
    return frame;
}

// The native publishes the constructed frame into g_CMainFrame (and the event
// bar and toolbar into their own globals) at the end of CreateObject, and
// clears it first thing in the destructor.  The port keeps one pointer: the
// event bar and toolbar are reached through the frame that owns them.
namespace {
C1MainFrame* g_active_main_frame = nullptr;
} // namespace

C1MainFrame::C1MainFrame() {
    // CreateObject is the allocation-time factory.  MFC has already run the
    // CFrameWnd base and every control member by the time this body executes,
    // so construct_frame_controls() records that step rather than repeating it.
    frame_policy_ = creatures1::application::CMainFrame::CreateObject(*this);
}

C1MainFrame::~C1MainFrame() {
    // Reset explicitly: ~CMainFrame calls back through this object, which must
    // still be complete when it does.
    frame_policy_.reset();
}

void C1MainFrame::construct_frame_controls() {
    embedded_kit_dispatch_ = {};
    embedded_kit_process_handles_ = {};
    active_embedded_tool_count_ = 0;
}

C1MainFrame* active_main_frame() { return g_active_main_frame; }

void C1MainFrame::publish_main_frame() { g_active_main_frame = this; }

void C1MainFrame::unpublish_main_frame() {
    if (g_active_main_frame == this) {
        g_active_main_frame = nullptr;
    }
}

void C1MainFrame::destroy_frame_controls() {
    // The controls are C1MainFrame data members, so MFC destroys them with the
    // frame.  The native's explicit teardown order is the compiler's here.
}

void C1MainFrame::terminate_launched_kit_processes() {
    KitProcessAdapter adapter(*this);
    creatures1::application::terminate_launched_kit_processes(adapter, 0);
}

std::string C1MainFrame::embedded_tool_message(std::size_t tool_index) const {
    return tool_index < embedded_kit_definitions_.size()
               ? embedded_kit_definitions_[tool_index].display_name
               : std::string();
}

std::string C1MainFrame::forward_default_message(
    std::uint32_t command_id) const {
    CString message;
    CFrameWnd::GetMessageString(static_cast<UINT>(command_id), message);
    return std::string(message.GetString());
}

creatures1::application::MainFrameWindowRect C1MainFrame::window_rect() const {
    RECT native_rect{};
    GetWindowRect(&native_rect);
    // Not native: maximised, the window's own size is the one it goes back
    // to; the maximising is saved beside it (save_window_rect).
    WINDOWPLACEMENT placement{};
    placement.length = sizeof(placement);
    if (IsZoomed() && GetWindowPlacement(&placement)) {
        native_rect = placement.rcNormalPosition;
    }
    return {native_rect.left, native_rect.top, native_rect.right,
            native_rect.bottom};
}

void C1MainFrame::stop_pipe_server() {
    if (pipe_server_boundary_ != nullptr) {
        pipe_server_boundary_->stop();
    }
}

void C1MainFrame::revoke_ole_factories() { COleObjectFactory::RevokeAll(); }

void C1MainFrame::forward_default_close() { CFrameWnd::OnClose(); }

bool C1MainFrame::window_still_exists() const {
    return ::IsWindow(GetSafeHwnd()) != FALSE;
}

void C1MainFrame::post_quit_message(int exit_code) {
    // CMainFrame::OnClose @ 0x00421900 ends with PostQuitMessage(0) and a
    // plain return, letting the message loop drain into ExitInstance.
    // Calling ExitProcess here skipped SFCApp::ExitInstance outright, so the
    // kit sweep, the pipe-server stop and the sound teardown never ran.
    ::PostQuitMessage(exit_code);
}

void C1MainFrame::shutdown_embedded_kit_tool(std::size_t tool_index) {
    WindowsEmbeddedKitHost host(*this);
    creatures1::application::shutdown_embedded_kit_tool(
        host, tool_index, active_embedded_tool_count_);
}

void C1MainFrame::update_document_world() {
    C1WindowsDocument* document =
        DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document == nullptr) {
        return;
    }
    try {
        document->update_world_tick();
    } catch (const std::exception& error) {
        document->recover_world_update_after_boundary_failure(error);
    } catch (CException* error) {
        char message[512] = {};
        if (error != nullptr) {
            error->GetErrorMessage(message, sizeof(message));
            error->Delete();
        }
        document->recover_world_update_after_boundary_failure(
            std::runtime_error(message[0] == '\0'
                                   ? "MFC world-update exception"
                                   : message));
    } catch (...) {
        document->recover_world_update_after_boundary_failure(
            std::runtime_error("unknown world-update exception"));
    }
    refresh_event_bar_status(*document);
}

// --- MainFrameActivationPlatform, folded onto the frame -------------------

void C1MainFrame::forward_activate_frame(int show_command) {
    activate_frame_native(show_command);
}

void C1MainFrame::rebuild_creature_selection_menu() {
    C1WindowsDocument* document =
        DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document != nullptr) {
        document->rebuild_creature_selection_menu();
    }
}

std::size_t C1MainFrame::favourite_place_count() const {
    const C1WindowsDocument* document = DYNAMIC_DOWNCAST(
        C1WindowsDocument,
        const_cast<C1MainFrame*>(this)->GetActiveDocument());
    return document == nullptr ? 0 : document->favourite_place_count();
}

std::string C1MainFrame::favourite_place_name(std::size_t index) const {
    const C1WindowsDocument* document = DYNAMIC_DOWNCAST(
        C1WindowsDocument,
        const_cast<C1MainFrame*>(this)->GetActiveDocument());
    return document == nullptr ? std::string()
                               : document->favourite_place_name(index);
}

creatures1::ui::MenuHandle* C1MainFrame::favourite_places_menu() {
    // find_camera_submenu hands back a handle owned by the menu platform, and
    // the platform dies with this call.  Returning that pointer left every
    // caller holding a dangling handle that happened to work until the stack
    // was reused -- removing a middle favourite place relabelled one entry and
    // then failed to remove the last.  Copy the HMENU into a frame-owned handle.
    C1NativeCreatureSelectionMenuPlatform menu_platform(*this);
    const auto* found = dynamic_cast<const C1NativeMenuHandle*>(
        creatures1::ui::find_camera_submenu(menu_platform));
    if (found == nullptr) {
        return nullptr;
    }
    camera_menu_handle_ = C1NativeMenuHandle(found->native_menu());
    return &camera_menu_handle_;
}

void C1MainFrame::show_missing_favourite_places_menu_warning() {
    AfxMessageBox("Creatures could not find the Camera menu.\n",
                  MB_ICONWARNING, 0);
}

void C1MainFrame::append_favourite_place_menu_item(
    creatures1::ui::MenuHandle& menu, std::uint32_t command_id,
    std::string_view name) {
    C1NativeCreatureSelectionMenuPlatform menu_platform(*this);
    menu_platform.append_item(menu, command_id, name);
}

// --- KitProcessAdapter ----------------------------------------------------

bool C1MainFrame::KitProcessAdapter::main_frame_exists() const {
    return g_active_main_frame != nullptr;
}

bool C1MainFrame::KitProcessAdapter::take_launched_kit_process(
    std::size_t slot) {
    if (slot >= creatures1::application::kEmbeddedKitSlotCount) {
        return false;
    }
    taken_process_ = frame_.embedded_kit_process_handle(slot);
    frame_.embedded_kit_process_handle(slot) = 0;
    return taken_process_ != 0;
}

bool C1MainFrame::KitProcessAdapter::query_taken_process_exit_code(
    std::uint32_t& exit_code) const {
    DWORD native_exit_code = 0;
    if (GetExitCodeProcess(reinterpret_cast<HANDLE>(taken_process_),
                           &native_exit_code) == FALSE) {
        return false;
    }
    exit_code = static_cast<std::uint32_t>(native_exit_code);
    return true;
}

bool C1MainFrame::KitProcessAdapter::debug_console_exists() const {
    return active_debug_console() != nullptr;
}

void C1MainFrame::KitProcessAdapter::log_kit_termination(std::size_t slot) {
    // TerminateLaunchedKitProcesses @ 00444b50 logs under category 0x2000.
    C1DebugConsoleDialog* console = active_debug_console();
    if (console != nullptr) {
        creatures1::common::debug_log(*console, 0x2000,
                                      "ToolTerminateAll: Terminating kit %d\n",
                                      static_cast<int>(slot));
    }
}

void C1MainFrame::KitProcessAdapter::terminate_taken_kit_process(
    std::uint32_t exit_code) {
    TerminateProcess(reinterpret_cast<HANDLE>(taken_process_),
                     static_cast<UINT>(exit_code));
}

void C1MainFrame::KitProcessAdapter::close_taken_kit_process() {
    CloseHandle(reinterpret_cast<HANDLE>(taken_process_));
    taken_process_ = 0;
}

bool C1MainFrame::create() {
    const RECT initial_rect{CW_USEDEFAULT, CW_USEDEFAULT, 640, 480};
    return Create(
               nullptr, "Creatures", WS_OVERLAPPEDWINDOW, initial_rect,
               nullptr, MAKEINTRESOURCEA(128), 0, nullptr) != FALSE;
}

void C1MainFrame::bind_pipe_server_boundary( creatures1::platform::WindowsPipeServerBoundary* boundary) {
    pipe_server_boundary_ = boundary;
}

BOOL C1MainFrame::PreCreateWindow(CREATESTRUCT& create_struct) {
    pending_pre_create_struct_ = &create_struct;
    pending_pre_create_result_ = FALSE;
    creatures1::application::MainFrameCreateParameters parameters;
    creatures1::application::prepare_main_frame_window(*this,
                                                        parameters);
    pending_pre_create_struct_ = nullptr;
    return pending_pre_create_result_;
}

void C1MainFrame::OnDestroy() {
    keep_display_awake(false);
    CFrameWnd::OnDestroy();
}

afx_msg void C1MainFrame::OnClose() {
    if (frame_policy_ == nullptr) {
        CFrameWnd::OnClose();
        return;
    }
    frame_policy_->OnClose();
}

afx_msg void C1MainFrame::OnViewToolbar() {
    ShowControlBar(&main_toolbar_, !main_toolbar_.IsWindowVisible(),
                   FALSE);
}

afx_msg void C1MainFrame::OnUpdateViewToolbar(CCmdUI* command_ui) {
    command_ui->SetCheck(main_toolbar_.IsWindowVisible());
}

afx_msg void C1MainFrame::OnViewStatusBar() {
    ShowControlBar(&event_bar_, !event_bar_.IsWindowVisible(), FALSE);
}

afx_msg void C1MainFrame::OnUpdateViewStatusBar(CCmdUI* command_ui) {
    command_ui->SetCheck(event_bar_.IsWindowVisible());
}

void C1MainFrame::PostNcDestroy() {
    // CFrameWnd::OnClose goes on using the frame after the document close
    // has destroyed its window, and CWnd::DestroyWindow is virtual, so
    // releasing the frame here leaves that tail call reading a freed vtable
    // and jumping to whatever the released memory holds.  The frame is handed
    // to the application instead and released once the message loop has
    // unwound, which is where the native still has it allocated.
    deferred_main_frame_release().reset(this);
}

creatures1::application::MainFrameWindowRect C1MainFrame::default_window_rect() const {
    return {0, 0, 640, 480};
}

bool C1MainFrame::read_saved_window_rect( creatures1::application::MainFrameWindowRect& rect) const {
    HKEY registry_key = nullptr;
    if (!open_c1_secondary_registry(registry_key, KEY_READ)) {
        return false;
    }
    RECT native_rect{};
    const bool result = read_c1_window_rect(registry_key, native_rect);
    RegCloseKey(registry_key);
    if (result) {
        rect = {native_rect.left, native_rect.top, native_rect.right,
                native_rect.bottom};
    }
    return result;
}

void C1MainFrame::save_window_rect( const creatures1::application::MainFrameWindowRect& rect) {
    HKEY registry_key = nullptr;
    if (!open_c1_secondary_registry(registry_key, KEY_SET_VALUE)) {
        return;
    }
    const RECT native_rect{rect.left, rect.top, rect.right, rect.bottom};
    write_c1_window_rect(registry_key, native_rect);
    // Not native: whether the window was maximised (the original saved only
    // the rectangle, so a maximised game came back as a big normal window).
    const DWORD maximised =
        GetSafeHwnd() != nullptr && IsZoomed() ? 1u : 0u;
    RegSetValueExA(registry_key, "Maximised", 0, REG_DWORD,
                   reinterpret_cast<const BYTE*>(&maximised), sizeof(maximised));
    RegCloseKey(registry_key);
}

bool C1MainFrame::saved_window_maximised() const {
    HKEY registry_key = nullptr;
    if (!open_c1_secondary_registry(registry_key, KEY_READ)) {
        return false;
    }
    std::uint32_t maximised = 0;
    const bool found = read_registry_dword(registry_key, "Maximised", maximised);
    RegCloseKey(registry_key);
    return found && maximised != 0;
}

int C1MainFrame::minimum_window_x() const {
    return GetSystemMetrics(SM_CXSCREEN);
}

int C1MainFrame::minimum_window_y() const {
    return GetSystemMetrics(SM_CYSCREEN);
}

void C1MainFrame::forward_default_pre_create( creatures1::application::MainFrameCreateParameters& parameters) {
    if (pending_pre_create_struct_ == nullptr) {
        return;
    }
    pending_pre_create_struct_->x = parameters.x;
    pending_pre_create_struct_->y = parameters.y;
    pending_pre_create_struct_->cx = parameters.width;
    pending_pre_create_struct_->cy = parameters.height;
    pending_pre_create_struct_->style = parameters.style;
    pending_pre_create_result_ =
        CFrameWnd::PreCreateWindow(*pending_pre_create_struct_);
}

std::string C1MainFrame::dispatch_pipe_command( std::string_view command) {
    return pipe_server_boundary_ == nullptr
               ? std::string("ERROR\x1eServer unavailable")
               : pipe_server_boundary_->dispatch_command(command);
}

void C1MainFrame::signal_pipe_server_command_complete() {
    if (pipe_server_boundary_ != nullptr) {
        pipe_server_boundary_->signal_command_complete();
    }
}

BEGIN_MESSAGE_MAP(C1MainFrame, CFrameWnd)
    ON_WM_CREATE()
    ON_WM_DESTROY()
    ON_WM_CLOSE()
    ON_COMMAND(0xe800, &C1MainFrame::OnViewToolbar)
    ON_UPDATE_COMMAND_UI(0xe800, &C1MainFrame::OnUpdateViewToolbar)
    ON_COMMAND(0xe801, &C1MainFrame::OnViewStatusBar)
    ON_UPDATE_COMMAND_UI(0xe801, &C1MainFrame::OnUpdateViewStatusBar)
    ON_COMMAND(107, &C1MainFrame::OnTipOfDay)
    // Recovered ToggleDebugLogCategory @ 00434a10 selects the mask bit with
    // (command_id - 0x8028) & 0x1f, so the Log popup is one contiguous range.
    ON_COMMAND_RANGE(32808, 32823, &C1MainFrame::OnToggleDebugLogCategory)
    ON_UPDATE_COMMAND_UI_RANGE(32808, 32823,
                               &C1MainFrame::OnUpdateToggleDebugLogCategory)
    ON_COMMAND(32870, &C1MainFrame::OnToggleDebugLogging)
    ON_UPDATE_COMMAND_UI(32870, &C1MainFrame::OnUpdateToggleDebugLogging)
    ON_COMMAND(32786, &C1MainFrame::OnToggleCreaturesBurble)
    ON_UPDATE_COMMAND_UI(32786, &C1MainFrame::OnUpdateToggleCreaturesBurble)
    ON_COMMAND(32840, &C1MainFrame::OnEuthanasia)
    ON_COMMAND(32865, &C1MainFrame::OnForceAgeing)
    ON_UPDATE_COMMAND_UI(32865, &C1MainFrame::OnUpdateForceAgeing)
    ON_COMMAND(32807, &C1MainFrame::OnInfectCurrentNorn)
    ON_COMMAND(32864, &C1MainFrame::OnImportCreature)
    ON_COMMAND(32863, &C1MainFrame::OnExportCurrentCreature)
    ON_UPDATE_COMMAND_UI(32863, &C1MainFrame::OnUpdateExportCurrentCreature)
    // Not native: File > Export Held Egg... and Import Egg..., clear of
    // the embedded kit tools' 0x8086-0x8099 range below.
    ON_COMMAND(32930, &C1MainFrame::OnExportHeldEgg)
    ON_UPDATE_COMMAND_UI(32930, &C1MainFrame::OnUpdateExportHeldEgg)
    ON_COMMAND(32931, &C1MainFrame::OnImportEgg)
    // Not native, developer only, and only with C1_FRAME_DUMP_DIR set:
    // 32940 dumps the rendered view, 32941 reports every gallery's drawing
    // tiers.  Reachable from CAOS as `sys: cmnd 32940` / `sys: cmnd 32941`.
    ON_COMMAND(32940, &C1MainFrame::OnDumpRendererFrame)
    ON_COMMAND(32941, &C1MainFrame::OnReportImageTiers)
    // Not native (neorender): View > Zoom 32944-32946, Maximum detail
    // 32947-32949, Creature's view size 32950-32951.
    ON_COMMAND_RANGE(32944, 32951, &C1MainFrame::OnViewScale)
    ON_UPDATE_COMMAND_UI_RANGE(32944, 32951, &C1MainFrame::OnUpdateViewScale)
    // Creature's view size > Automatic.
    ON_COMMAND_RANGE(kViewEyeZoomAuto, kViewEyeZoomAuto, &C1MainFrame::OnViewScale)
    ON_UPDATE_COMMAND_UI_RANGE(kViewEyeZoomAuto, kViewEyeZoomAuto,
                               &C1MainFrame::OnUpdateViewScale)
    // View > Smooth motion.
    ON_COMMAND(32952, &C1MainFrame::OnSmoothMotion)
    ON_UPDATE_COMMAND_UI(32952, &C1MainFrame::OnUpdateSmoothMotion)
    // View > World speed, 32953-32956.
    ON_COMMAND_RANGE(32953, 32956, &C1MainFrame::OnWorldSpeed)
    ON_UPDATE_COMMAND_UI_RANGE(32953, 32956, &C1MainFrame::OnUpdateWorldSpeed)
    // View > Developer view > Show rooms.
    ON_COMMAND(kShowRooms, &C1MainFrame::OnShowRooms)
    ON_UPDATE_COMMAND_UI(kShowRooms, &C1MainFrame::OnUpdateShowRooms)
    // Not native: View > Toolbar size, 32959-32961.
    ON_COMMAND_RANGE(kToolbarSizeFirst, kToolbarSizeFirst + 2,
                     &C1MainFrame::OnToolbarSize)
    ON_UPDATE_COMMAND_UI_RANGE(kToolbarSizeFirst, kToolbarSizeFirst + 2,
                               &C1MainFrame::OnUpdateToolbarSize)
    // Not native: View > Keep display awake.
    ON_COMMAND(kKeepDisplayAwake, &C1MainFrame::OnKeepDisplayAwake)
    ON_UPDATE_COMMAND_UI(kKeepDisplayAwake,
                         &C1MainFrame::OnUpdateKeepDisplayAwake)
    ON_WM_SYSCOMMAND()
    ON_COMMAND(32804, &C1MainFrame::OnCreateMaleNorn)
    ON_COMMAND(32805, &C1MainFrame::OnCreateFemaleNorn)
    ON_COMMAND(32897, &C1MainFrame::OnMuteCreatureVoices)
    ON_UPDATE_COMMAND_UI(32897, &C1MainFrame::OnUpdateMuteCreatureVoices)
    ON_COMMAND(32839, &C1MainFrame::OnAddFavouritePlace)
    ON_COMMAND(32867, &C1MainFrame::OnRemoveFavouritePlace)
    ON_UPDATE_COMMAND_UI(32839, &C1MainFrame::OnUpdateAddFavouritePlace)
    ON_UPDATE_COMMAND_UI(32867, &C1MainFrame::OnUpdateRemoveFavouritePlace)
    ON_COMMAND(32896, &C1MainFrame::OnShowCaosConsole)
    ON_UPDATE_COMMAND_UI(32896, &C1MainFrame::OnUpdateShowCaosConsole)
    ON_COMMAND(32869, &C1MainFrame::OnShowDebugConsole)
    ON_UPDATE_COMMAND_UI(32869, &C1MainFrame::OnUpdateShowDebugConsole)
    ON_COMMAND(32771, &C1MainFrame::OnToggleEyeView)
    ON_UPDATE_COMMAND_UI(32771, &C1MainFrame::OnUpdateToggleEyeView)
    ON_COMMAND(32777, &C1MainFrame::OnInstantVerbVocabulary)
    // The original's frame message map sends Help Topics (ID_HELP_FINDER),
    // F1 (ID_HELP), Shift+F1 (ID_CONTEXT_HELP) and ID_DEFAULT_HELP to MFC's
    // CWnd::OnHelpFinder (import 0x00450888, entries at 0x004554a8): the
    // application's help file, CREATURES.HLP beside the exe, opens at its
    // Help Topics.
    ON_COMMAND(ID_HELP_FINDER, &CWnd::OnHelpFinder)
    ON_COMMAND(ID_HELP, &CWnd::OnHelpFinder)
    ON_COMMAND(ID_CONTEXT_HELP, &CWnd::OnHelpFinder)
    ON_COMMAND(ID_DEFAULT_HELP, &CWnd::OnHelpFinder)
    ON_COMMAND_RANGE(0x8086, 0x8099, &C1MainFrame::OnEmbeddedKitTool)
    ON_UPDATE_COMMAND_UI_RANGE(0x8086, 0x8099,
                               &C1MainFrame::OnUpdateEmbeddedKitTool)
    ON_COMMAND_RANGE(40000, 40099, &C1MainFrame::OnSelectCreature)
    ON_COMMAND_RANGE(0x8053, 0x8058, &C1MainFrame::OnFavouritePlace)
    // The Home key: the first favourite place.
    ON_COMMAND_RANGE(0x8067, 0x8067, &C1MainFrame::OnFavouritePlace)
    ON_COMMAND(32783, &C1MainFrame::OnCameraTrackSelectedCreature)
    ON_UPDATE_COMMAND_UI(32783,
                         &C1MainFrame::OnUpdateCameraTrackSelectedCreature)
    ON_COMMAND(32774, &C1MainFrame::OnInfiniteWorld)
    ON_UPDATE_COMMAND_UI(32774, &C1MainFrame::OnUpdateInfiniteWorld)
    ON_COMMAND(32866, &C1MainFrame::OnSmoothScrolling)
    ON_UPDATE_COMMAND_UI(32866, &C1MainFrame::OnUpdateSmoothScrolling)
    ON_COMMAND(32891, &C1MainFrame::OnMuteSounds)
    ON_COMMAND(32892, &C1MainFrame::OnInformativeCreaturesMenu)
    ON_UPDATE_COMMAND_UI(32891, &C1MainFrame::OnUpdateMuteSounds)
    ON_UPDATE_COMMAND_UI(32892, &C1MainFrame::OnUpdateInformativeCreaturesMenu)
    ON_COMMAND(32894, &C1MainFrame::OnVolume)
    ON_COMMAND(32970, &C1MainFrame::OnLibreFixes)
    ON_COMMAND(32832, &C1MainFrame::OnWebConnect)
    ON_COMMAND(57664, &C1MainFrame::OnAbout)
    ON_WM_TIMER()
    ON_WM_QUERYNEWPALETTE()
    ON_WM_PALETTECHANGED()
    ON_WM_GETMINMAXINFO()
    ON_WM_INITMENUPOPUP()
    ON_MESSAGE(0x402, &C1MainFrame::OnPipeServerCommand)
    ON_MESSAGE(0x401, &C1MainFrame::OnShutdownEmbeddedKitTool)
    // MFC routes every tooltip request with id 0 (the command is in
    // idFrom), so these take all of them, as CFrameWnd's own entries do,
    // and hide CFrameWnd's handler: OnKitToolTipText answers a kit's button
    // and passes every other request to CFrameWnd::OnToolTipText.
    ON_NOTIFY_EX_RANGE(TTN_NEEDTEXTA, 0, 0xffff, &C1MainFrame::OnKitToolTipText)
    ON_NOTIFY_EX_RANGE(TTN_NEEDTEXTW, 0, 0xffff, &C1MainFrame::OnKitToolTipText)
END_MESSAGE_MAP()

namespace {

// The KeepDisplayAwake setting, off unless chosen.
bool keep_display_awake_setting() {
    std::uint32_t value = 0;
    HKEY key = nullptr;
    if (open_c1_secondary_registry(key, KEY_READ)) {
        if (!read_registry_dword(key, "KeepDisplayAwake", value)) {
            value = 0;
        }
        RegCloseKey(key);
    }
    return value != 0;
}

} // namespace

int C1MainFrame::OnCreate(LPCREATESTRUCT create_struct) {
    pending_create_struct_ = create_struct;
    const int result = creatures1::application::initialize_main_frame(*this);
    pending_create_struct_ = nullptr;
    if (result == 0) {
        keep_display_awake(keep_display_awake_setting());
    }
    return result;
}

LRESULT C1MainFrame::OnPipeServerCommand(WPARAM wparam, LPARAM) {
    auto* posted_command =
        reinterpret_cast<creatures1::scripting::PipeServerCommandHandle*>(
            wparam);
    return creatures1::application::handle_pipe_server_command(
        *this, posted_command);
}

// LibreCreatures deviation.  MFC takes a toolbar tooltip from the string
// resource for the button's command, and the kit buttons' entries are a
// fixed table for slots 0-9 copied from the original: some are empty (in
// English the Biochemistry, Observation and Injector kits'), the
// languages disagree, and slots 10 and up have none.  The status bar text
// already comes from each kit's Tool<N> registration (GetMessageString);
// the tooltip now does too, with the kit's name as the Tools menu shows it.
// Other buttons, and a slot with no registration, keep MFC's lookup.
BOOL C1MainFrame::OnKitToolTipText(UINT id, NMHDR* header, LRESULT* result) {
    // Native takes every tooltip from its string table (original-bugs.md
    // row 67).
    if (!LC_FIX(67)) {
        return CFrameWnd::OnToolTipText(id, header, result);
    }
    constexpr UINT kFirstKitCommand = 0x8086;
    const auto* text_a = reinterpret_cast<TOOLTIPTEXTA*>(header);
    const auto* text_w = reinterpret_cast<TOOLTIPTEXTW*>(header);
    const UINT flags = header->code == TTN_NEEDTEXTA ? text_a->uFlags : text_w->uFlags;
    const UINT_PTR command = header->idFrom;
    if ((flags & TTF_IDISHWND) != 0 || command < kFirstKitCommand ||
        command >= kFirstKitCommand + embedded_kit_definitions().size() ||
        embedded_kit_definitions()[command - kFirstKitCommand]
            .display_name.empty()) {
        return CFrameWnd::OnToolTipText(id, header, result);
    }
    const std::string& name =
        embedded_kit_definitions()[command - kFirstKitCommand].display_name;
    if (header->code == TTN_NEEDTEXTA) {
        auto* tip = reinterpret_cast<TOOLTIPTEXTA*>(header);
        strncpy_s(tip->szText, name.c_str(), _TRUNCATE);
    } else {
        auto* tip = reinterpret_cast<TOOLTIPTEXTW*>(header);
        MultiByteToWideChar(CP_ACP, 0, name.c_str(), -1, tip->szText,
                            static_cast<int>(_countof(tip->szText)));
        tip->szText[_countof(tip->szText) - 1] = L'\0';
    }
    *result = 0;
    // As MFC's own handler does: keep the tooltip above other windows.
    ::SetWindowPos(header->hwndFrom, HWND_TOP, 0, 0, 0, 0,
                   SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOMOVE | SWP_NOOWNERZORDER);
    return TRUE;
}

LRESULT C1MainFrame::OnShutdownEmbeddedKitTool(WPARAM tool_index, LPARAM) {
    // Native: `if (tool_index < 0x14) { ShutdownEmbeddedKitTool(tool_index); }
    // return 0;` -- 20 embedded-tool slots, same bound as the rest of the
    // embedded-kit machinery.
    creatures1::common::lab_trace(creatures1::common::LabTrace::kits,
                                  "shutdown message slot=%u",
                                  static_cast<unsigned>(tool_index));
    if (tool_index < 0x14) {
        shutdown_embedded_kit_tool(static_cast<std::size_t>(tool_index));
    }
    return 0;
}

int C1MainFrame::create_frame_base() {
    return pending_create_struct_ == nullptr
               ? -1
               : CFrameWnd::OnCreate(pending_create_struct_);
}

creatures1::application::MainMenuHandle* C1MainFrame::root_menu() {
    CMenu* menu = GetMenu();
    main_menu_handle_.reset(menu == nullptr ? nullptr : menu->GetSafeHmenu());
    return main_menu_handle_.native_menu() == nullptr ? nullptr
                                                       : &main_menu_handle_;
}

std::size_t C1MainFrame::menu_item_count(
    const creatures1::application::MainMenuHandle& menu) const {
    const auto* native = dynamic_cast<const C1NativeMainMenuHandle*>(&menu);
    if (native == nullptr || native->native_menu() == nullptr) {
        return 0;
    }
    const int count = ::GetMenuItemCount(native->native_menu());
    return count < 0 ? 0 : static_cast<std::size_t>(count);
}

const char* C1MainFrame::menu_item_text(
    const creatures1::application::MainMenuHandle& menu,
    std::size_t position) const {
    const auto* native = dynamic_cast<const C1NativeMainMenuHandle*>(&menu);
    if (native == nullptr || native->native_menu() == nullptr ||
        position > static_cast<std::size_t>(UINT_MAX)) {
        return nullptr;
    }
    std::array<char, 256> text{};
    const int length = ::GetMenuStringA(
        native->native_menu(), static_cast<UINT>(position), text.data(),
        static_cast<int>(text.size()), MF_BYPOSITION);
    if (length <= 0) {
        main_menu_item_text_.clear();
        return nullptr;
    }
    main_menu_item_text_.assign(text.data(), static_cast<std::size_t>(length));
    return main_menu_item_text_.c_str();
}

bool C1MainFrame::replace_menu_item_text(
    creatures1::application::MainMenuHandle& menu, std::size_t position,
    std::uint32_t string_resource_id) {
    auto* native = dynamic_cast<C1NativeMainMenuHandle*>(&menu);
    if (native == nullptr || native->native_menu() == nullptr ||
        position > static_cast<std::size_t>(UINT_MAX)) {
        return false;
    }
    CStringA localized_text;
    if (!localized_text.LoadStringA(static_cast<UINT>(string_resource_id))) {
        return false;
    }
    return ::ModifyMenuA(native->native_menu(), static_cast<UINT>(position),
                          MF_BYPOSITION | MF_STRING, 0,
                          localized_text.GetString()) != FALSE;
}

void C1MainFrame::show_missing_root_menu_warning() {
    AfxMessageBox("Creatures could not find root menu.\n", MB_ICONWARNING, 0);
}

void C1MainFrame::show_unsupported_language_warning() {
    AfxMessageBox(
        "Creatures failed to localise all menu items.\n"
        "This version does not support your Window's language.\n"
        "Contact CyberLife Technology Limited for information on supported "
        "languages.",
        MB_ICONWARNING, 0);
}

[[noreturn]] void C1MainFrame::terminate_process(int exit_code) {
    ::ExitProcess(static_cast<UINT>(exit_code));
}

BEGIN_MESSAGE_MAP(C1MainToolBar, CToolBar)
    ON_WM_ERASEBKGND()
END_MESSAGE_MAP()

BOOL C1MainToolBar::OnEraseBkgnd(CDC* dc) {
    // Native's MyToolBar leaves erasing to the system ToolbarWindow32 class,
    // which on Windows fills COLOR_BTNFACE.  Wine's comctl32 toolbar erases
    // nothing, so the bar showed black and a button changing state (the eye
    // view check) kept its old pixels under the new glyph.  Fill explicitly.
    // CControlBar::EraseNonClient sends this with a window DC clipped to
    // the border area, so fill whatever the DC exposes, not just the client.
    CRect exposed;
    dc->GetClipBox(&exposed);
    dc->FillSolidRect(&exposed, ::GetSysColor(COLOR_BTNFACE));
    return TRUE;
}

namespace {

// Not native: the toolbar art is 1996 pixel art drawn for 96 DPI.  The
// game's manifest declares it DPI aware, so above 100% display scaling
// Windows enlarges the menus and the status bar but leaves the toolbar at
// its pixel size.  The toolbar enlarges itself instead, by the whole
// multiple nearest the display scale (125% stays 1x, 150% to 200% are 2x),
// so every picture pixel stays a sharp square.  View > Toolbar size can
// fix it at normal or double instead.
int toolbar_dpi() {
    const HDC screen = ::GetDC(nullptr);
    const int dpi = screen != nullptr ? ::GetDeviceCaps(screen, LOGPIXELSY) : 96;
    if (screen != nullptr) {
        ::ReleaseDC(nullptr, screen);
    }
    return dpi > 96 ? dpi : 96;
}

// The ToolbarSize setting: 0 automatic, 1 normal, 2 double.
std::uint32_t toolbar_size_setting() {
    std::uint32_t value = 0;
    HKEY key = nullptr;
    if (open_c1_secondary_registry(key, KEY_READ)) {
        if (!read_registry_dword(key, "ToolbarSize", value)) {
            value = 0;
        }
        RegCloseKey(key);
    }
    return value <= 2 ? value : 0;
}

int automatic_toolbar_scale() {
    const int scale = (toolbar_dpi() + 48) / 96;
    return scale > 1 ? scale : 1;
}

// Worked out once: every picture added to the toolbar during the session,
// kit icons included, has to be the size its image list was made for.
int toolbar_scale() {
    static const int scale = [] {
        const std::uint32_t setting = toolbar_size_setting();
        return setting == 0 ? automatic_toolbar_scale()
                            : static_cast<int>(setting);
    }();
    return scale;
}

// A copy of `source` with every pixel repeated `scale` times each way.
HBITMAP scale_toolbar_bitmap(HBITMAP source, int scale) {
    BITMAP info{};
    if (source == nullptr ||
        ::GetObject(source, sizeof(info), &info) != sizeof(info)) {
        return nullptr;
    }
    const int width = info.bmWidth * scale;
    const int height = info.bmHeight * scale;
    const HDC screen = ::GetDC(nullptr);
    const HDC from = ::CreateCompatibleDC(screen);
    const HDC to = ::CreateCompatibleDC(screen);
    HBITMAP result = screen != nullptr
                         ? ::CreateCompatibleBitmap(screen, width, height)
                         : nullptr;
    bool copied = false;
    if (from != nullptr && to != nullptr && result != nullptr) {
        const HGDIOBJ old_from = ::SelectObject(from, source);
        const HGDIOBJ old_to = ::SelectObject(to, result);
        if (old_from != nullptr && old_from != HGDI_ERROR &&
            old_to != nullptr && old_to != HGDI_ERROR) {
            ::SetStretchBltMode(to, COLORONCOLOR);
            copied = ::StretchBlt(to, 0, 0, width, height, from, 0, 0,
                                  info.bmWidth, info.bmHeight,
                                  SRCCOPY) != FALSE;
        }
        if (old_from != nullptr && old_from != HGDI_ERROR) {
            ::SelectObject(from, old_from);
        }
        if (old_to != nullptr && old_to != HGDI_ERROR) {
            ::SelectObject(to, old_to);
        }
    }
    // A bitmap whose copy failed holds no valid picture: return none.
    if (!copied && result != nullptr) {
        ::DeleteObject(result);
        result = nullptr;
    }
    if (from != nullptr) ::DeleteDC(from);
    if (to != nullptr) ::DeleteDC(to);
    if (screen != nullptr) ::ReleaseDC(nullptr, screen);
    return result;
}

} // namespace

bool C1MainFrame::WindowsToolbarPlatform::create_toolbar(
    std::uintptr_t parent_window, std::uint32_t window_style,
    std::uint32_t control_id) {
    return frame_.main_toolbar_.Create(reinterpret_cast<CWnd*>(parent_window),
                                       window_style, control_id) != FALSE;
}

bool C1MainFrame::WindowsToolbarPlatform::load_toolbar_bitmap(
    std::uint32_t resource_id) {
    const int scale = toolbar_scale();
    if (scale <= 1) {
        return frame_.main_toolbar_.LoadBitmap(resource_id) != FALSE;
    }
    // CToolBar::LoadBitmap's own steps, with the picture enlarged and the
    // button and image sizes (CToolBar's defaults, 23 x 22 and 16 x 15)
    // scaled to match.
    const LPCTSTR name = MAKEINTRESOURCE(resource_id);
    const HINSTANCE instance = AfxFindResourceHandle(name, RT_BITMAP);
    const HRSRC resource = ::FindResource(instance, name, RT_BITMAP);
    if (resource == nullptr) {
        return false;
    }
    const HBITMAP plain = AfxLoadSysColorBitmap(instance, resource);
    const HBITMAP scaled = scale_toolbar_bitmap(plain, scale);
    if (plain != nullptr) {
        ::DeleteObject(plain);
    }
    if (scaled == nullptr) {
        return false;
    }
    frame_.main_toolbar_.SetSizes(
        CSize(23 * scale, 22 * scale), CSize(16 * scale, 15 * scale));
    if (frame_.main_toolbar_.SetBitmap(scaled) == FALSE) {
        ::DeleteObject(scaled);
        return false;
    }
    return true;
}

bool C1MainFrame::WindowsToolbarPlatform::set_button_count(
    std::uint32_t count) {
    return frame_.main_toolbar_.SetButtons(nullptr,
                                           static_cast<int>(count)) != FALSE;
}

bool C1MainFrame::WindowsToolbarPlatform::set_button(
    std::uint32_t index, std::uint32_t command_id, std::uint32_t style,
    std::uint32_t image_index) {
    // A separator's "image" is its width (button 0's is the room left for
    // the creature selector), so it grows with the buttons.
    int image = static_cast<int>(image_index);
    if ((style & TBBS_SEPARATOR) != 0) {
        image *= toolbar_scale();
    }
    frame_.main_toolbar_.SetButtonInfo(
        static_cast<int>(index), static_cast<UINT>(command_id),
        static_cast<UINT>(style), image);
    return true;
}

std::uint32_t C1MainFrame::WindowsToolbarPlatform::button_command(
    std::uint32_t index) const {
    TBBUTTON button_info{};
    if (!frame_.main_toolbar_.GetToolBarCtrl().GetButton(
            static_cast<int>(index), &button_info)) {
        return 0;
    }
    return static_cast<std::uint32_t>(button_info.idCommand);
}

void C1MainFrame::WindowsToolbarPlatform::remove_button(std::uint32_t index) {
    frame_.main_toolbar_.GetToolBarCtrl().DeleteButton(
        static_cast<int>(index));
}

creatures1::ui::ToolbarRect C1MainFrame::WindowsToolbarPlatform::item_rect(
    std::uint32_t index) const {
    CRect rect;
    frame_.main_toolbar_.GetItemRect(static_cast<int>(index), &rect);
    return {rect.left, rect.top, rect.right, rect.bottom};
}

bool C1MainFrame::WindowsToolbarPlatform::create_creature_selector(
    const creatures1::ui::ToolbarRect& rect,
    std::uintptr_t /*parent_window*/, std::uint32_t control_id) {
    // MyToolBar::Create parents the selector to the toolbar itself, not to
    // whatever parent_window the frame passed into create_toolbar -- this
    // adapter already knows that toolbar, so the generic handle argument
    // is unused here.
    // The dropped-down list's height is fixed in 96 DPI pixels.
    CRect selector_rect(rect.left, rect.top, rect.right,
                        rect.top + (rect.bottom - rect.top) * toolbar_scale());
    return frame_.creature_selector_.Create(
               WS_VISIBLE | WS_VSCROLL | CBS_DROPDOWN, selector_rect,
               &frame_.main_toolbar_,
               static_cast<UINT>(control_id)) != FALSE;
}

void C1MainFrame::WindowsToolbarPlatform::
    populate_embedded_kit_menu_and_toolbar() {
    frame_.populate_embedded_kit_menu_and_toolbar();
}

bool C1MainFrame::WindowsToolbarPlatform::uses_system_gui_font() const {
    return GetSystemMetrics(0x2a) != 0;
}

bool C1MainFrame::WindowsToolbarPlatform::set_selector_font(
    const creatures1::ui::ToolbarFontSpec& font) {
    // The height is in 96 DPI pixels; it grows with the rest of the toolbar.
    frame_.selector_font_.CreateFontA(
        font.height * toolbar_scale(), 0, 0, 0, font.weight, FALSE, FALSE, 0, ANSI_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        FF_DONTCARE, std::string(font.family).c_str());
    if (frame_.selector_font_.GetSafeHandle() == nullptr) {
        return false;
    }
    frame_.creature_selector_.SetFont(&frame_.selector_font_, TRUE);
    return true;
}

void C1MainFrame::WindowsToolbarPlatform::use_default_selector_font() {
    frame_.creature_selector_.SetFont(
        CFont::FromHandle(static_cast<HFONT>(::GetStockObject(SYSTEM_FONT))),
        TRUE);
}

void C1MainFrame::WindowsToolbarPlatform::apply_selector_font() {
    // Both branches above already call SetFont at the point they resolve
    // their font, matching MyToolBar::Create exactly.  At 96 DPI the box
    // then reaches the bottom of the toolbar buttons, as in the original.
    // An enlarged toolbar keeps that: the box's selection field grows (or
    // shrinks) until the box ends where the buttons do.
    if (toolbar_scale() <= 1) {
        return;
    }
    CToolBar& bar = frame_.main_toolbar_;
    CComboBox& selector = frame_.creature_selector_;
    const int count = bar.GetToolBarCtrl().GetButtonCount();
    CRect button;
    bool found = false;
    for (int index = 0; index < count && !found; ++index) {
        if ((bar.GetButtonStyle(index) & TBBS_SEPARATOR) == 0) {
            bar.GetItemRect(index, &button);
            found = true;
        }
    }
    if (!found || selector.GetSafeHwnd() == nullptr) {
        return;
    }
    CRect box;
    selector.GetWindowRect(&box);
    bar.ScreenToClient(&box);
    const int missing = button.bottom - box.bottom;
    const int field = selector.GetItemHeight(-1);
    if (missing != 0 && field != CB_ERR && field + missing > 0) {
        selector.SetItemHeight(-1, static_cast<UINT>(field + missing));
    }
}

bool C1MainFrame::WindowsToolbarPlatform::file_exists(
    std::string_view path) const {
    return GetFileAttributesA(std::string(path).c_str()) !=
           INVALID_FILE_ATTRIBUTES;
}

creatures1::ui::BitmapHandle
C1MainFrame::WindowsToolbarPlatform::load_bitmap_file(std::string_view path,
                                                       std::uint32_t width,
                                                       std::uint32_t height) {
    const HBITMAP bitmap = static_cast<HBITMAP>(
        LoadImageA(nullptr, std::string(path).c_str(), IMAGE_BITMAP,
                  static_cast<int>(width), static_cast<int>(height),
                  // AddKitToolbarBitmapFromProgId @ 0x00443ff0 passes
                  // 0x1010: the 3D-colour mapping turns the bitmap's
                  // silver, grey and light grey into the button face and
                  // shadow colours, so a kit icon drawn on 1996 silver has
                  // no grey square on a modern toolbar.
                  LR_LOADFROMFILE | LR_LOADMAP3DCOLORS));
    // A kit's icon joins the toolbar's image list, so it is enlarged the
    // same way as the toolbar's own pictures.
    const int scale = toolbar_scale();
    if (bitmap != nullptr && scale > 1) {
        const HBITMAP scaled = scale_toolbar_bitmap(bitmap, scale);
        DeleteObject(bitmap);
        return reinterpret_cast<creatures1::ui::BitmapHandle>(scaled);
    }
    return reinterpret_cast<creatures1::ui::BitmapHandle>(bitmap);
}

std::int32_t C1MainFrame::WindowsToolbarPlatform::add_bitmap_to_toolbar(
    creatures1::ui::BitmapHandle bitmap) {
    return frame_.main_toolbar_.GetToolBarCtrl().AddBitmap(
        1, CBitmap::FromHandle(reinterpret_cast<HBITMAP>(bitmap)));
}

void C1MainFrame::WindowsToolbarPlatform::destroy_bitmap(
    creatures1::ui::BitmapHandle bitmap) {
    DeleteObject(reinterpret_cast<HBITMAP>(bitmap));
}

bool C1MainFrame::create_main_toolbar() {
    // MyToolBar::Create's button/trim/selector/font policy now lives in
    // creatures1::ui::MainToolbar (ui/toolbars.cpp), exercised through the
    // WindowsToolbarPlatform adapter above; this function only supplies the
    // parent handle the policy needs to create the real CToolBar.
    WindowsToolbarPlatform platform(*this);
    return creatures1::ui::MainToolbar(platform).create(
        reinterpret_cast<std::uintptr_t>(static_cast<CWnd*>(this)));
}

bool C1MainFrame::set_status_bar_indicators(
    const creatures1::application::MainFrameStatusIndicatorState& indicators) {
    std::array<UINT, 14> native_indicators{};
    for (std::size_t index = 0; index < native_indicators.size(); ++index) {
        native_indicators[index] = static_cast<UINT>(indicators.command_ids[index]);
    }
    return event_bar_.Create(this, 0x50008200, 0xe801) != FALSE &&
           event_bar_.SetIndicators(native_indicators.data(),
                                    static_cast<int>(native_indicators.size())) != FALSE;
}

creatures1::application::MainFrameStatusPaneInfo C1MainFrame::status_pane_info(
    std::size_t pane_index) const {
    if (pane_index > static_cast<std::size_t>(INT_MAX)) {
        return {};
    }
    UINT command_id = 0;
    UINT style = 0;
    int width = 0;
    event_bar_.GetPaneInfo(static_cast<int>(pane_index), command_id, style,
                           width);
    return {command_id, style, width};
}

void C1MainFrame::set_status_pane_info(
    std::size_t pane_index,
    const creatures1::application::MainFrameStatusPaneInfo& info) {
    if (pane_index > static_cast<std::size_t>(INT_MAX)) {
        return;
    }
    event_bar_.SetPaneInfo(static_cast<int>(pane_index),
                           static_cast<UINT>(info.command_id),
                           static_cast<UINT>(info.style_flags), info.width);
}

std::uint32_t C1MainFrame::privilege_level() const {
    return g_active_app_state == nullptr
               ? 0
               : static_cast<std::uint32_t>(
                     g_active_app_state->privilege_level);
}

void C1MainFrame::remove_menu_item_by_position(
    creatures1::application::MainMenuHandle& menu, std::size_t position) {
    auto* native = dynamic_cast<C1NativeMainMenuHandle*>(&menu);
    if (native != nullptr && native->native_menu() != nullptr &&
        position <= static_cast<std::size_t>(UINT_MAX)) {
        ::RemoveMenu(native->native_menu(), static_cast<UINT>(position),
                     MF_BYPOSITION);
        DrawMenuBar();
    }
}

void C1MainFrame::populate_embedded_kit_menu_and_toolbar() {
    C1NativeEmbeddedKitMenuPlatform platform(*this);
    creatures1::application::populate_embedded_kit_menu_and_toolbar(platform);
}

void C1MainFrame::publish_embedded_kit_definition(
    std::size_t tool_index,
    const creatures1::application::EmbeddedKitToolDefinition& definition,
    std::uint8_t /*adjusted_type_code*/) {
    if (tool_index < embedded_kit_definitions_.size()) {
        embedded_kit_definitions_[tool_index] = definition;
    }
}

void C1MainFrame::set_embedded_kit_toolbar_button(
    std::size_t tool_index, std::uint32_t command_id, int image_index) {
    if (tool_index >= 20 || image_index < 0) {
        return;
    }
    const int button_index = 0x0f + static_cast<int>(tool_index);
    CToolBarCtrl& control = main_toolbar_.GetToolBarCtrl();
    if (button_index == control.GetButtonCount()) {
        // The start removed the spare buttons, so a kit that registers
        // itself while the game runs has none yet.  SetButtonInfo would add
        // one with whatever the stack holds for its text.
        TBBUTTON button{};
        button.fsState = TBSTATE_ENABLED;
        button.iString = -1;
        control.AddButtons(1, &button);
    }
    main_toolbar_.SetButtonInfo(button_index, static_cast<UINT>(command_id),
                                 TBBS_BUTTON, image_index);
}

int C1MainFrame::add_kit_toolbar_bitmap(std::string_view prog_id) {
    // This was previously a permanent stub returning -1, so every kit --
    // on every platform, not only under Wine -- fell straight through to
    // the shared toolbar bitmap's type-code slot, which is a different
    // image than the kit's own icon. The four-step native sequence
    // (resolve the COM local server path, swap its extension for .bmp,
    // load that file, add it to the toolbar) is implemented once as
    // creatures1::ui::add_kit_toolbar_bitmap (ui/toolbars.cpp); this wires
    // it to the real toolbar and COM resolver instead of duplicating it.
    WindowsToolbarPlatform platform(*this);
    WindowsComLocalServer com_resolver;
    return creatures1::ui::add_kit_toolbar_bitmap(platform, com_resolver,
                                                  prog_id);
}

void C1MainFrame::GetMessageString(UINT command_id, CString& message) const {
    if (frame_policy_ == nullptr) {
        CFrameWnd::GetMessageString(command_id, message);
        return;
    }
    message = frame_policy_->GetMessageString(
                                 static_cast<std::uint32_t>(command_id))
                  .c_str();
}

void C1MainFrame::refresh_event_bar_status(C1WindowsDocument& document) {
    C1EventBarStatusAdapter status(event_bar_, document);
    C1EventBarObjectAdapter objects(event_bar_, document);
    event_bar_.refresh_object_display_panes(status, objects);
}

void C1MainFrame::add_event_bar_object(
    C1WindowsDocument& document, creatures1::objects::Object* object) {
    // The EventBar owns duplicate suppression, capacity eviction, pane refresh,
    // and rejection of null references before touching the native panes.
    C1EventBarObjectAdapter objects(event_bar_, document);
    event_bar_.add_object(object, objects);
}

void C1MainFrame::remove_event_bar_object(
    C1WindowsDocument& document, creatures1::objects::Object& object,
    bool remove_all_entries) {
    C1EventBarObjectAdapter objects(event_bar_, document);
    event_bar_.remove_object(&object, remove_all_entries, objects);
}

void C1MainFrame::bind_event_bar_document(C1WindowsDocument* document) {
    event_bar_.bind_document(document);
}

void C1MainFrame::serialize_main_toolbar(
    creatures1::ui::ToolbarArchiveApi& archive) {
    class Selector final : public creatures1::ui::CreatureSelectorApi {
    public:
        explicit Selector(CComboBox& combo) : combo_(combo) {}

        void clear() override { combo_.ResetContent(); }
        std::size_t count() const override {
            const int count = combo_.GetCount();
            return count < 0 ? 0 : static_cast<std::size_t>(count);
        }
        std::string text_at(std::size_t index) const override {
            if (index >= count()) {
                return {};
            }
            CStringA text;
            combo_.GetLBText(static_cast<int>(index), text);
            return text.GetString();
        }
        void add(std::string_view value) override {
            combo_.AddString(CStringA(std::string(value).c_str()));
        }

    private:
        CComboBox& combo_;
    } selector(creature_selector_);

    creatures1::ui::serialize_main_toolbar(archive, selector);
}

void C1MainFrame::serialize_event_bar(
    creatures1::ui::EventBarArchiveApi& archive) {
    event_bar_.semantic_event_bar().serialize(archive);
}

void C1MainFrame::set_coordinate_status(std::string_view text) {
    event_bar_.SetPaneText(0, CStringA(std::string(text).c_str()));
}

void C1MainFrame::clear_coordinate_status() {
    event_bar_.SetPaneText(0, "");
}

void C1MainFrame::invalidate_main_toolbar() {
    if (main_toolbar_.GetSafeHwnd() != nullptr) {
        main_toolbar_.Invalidate(FALSE);
    }
}

void C1MainFrame::forward_default_query_new_palette() {
    // KNOWN DIVERGENCE, not yet fixed: native CMainFrame::OnQueryNewPalette
    // (0x004218a0) does NOT call CFrameWnd::OnQueryNewPalette() on itself --
    // the raw disassembly loads g_SFCView into ECX before the call, so it
    // invokes CWnd::Default() on the SFCView instead, then unconditionally
    // tail-jumps into CWorldRenderer::RealizePalette() and returns its
    // result directly (no "was anything realized" branch at all). This
    // forward-on-self-and-conditionally-invalidate shape is this project's
    // own approximation, not a match for that unusual cross-window forward.
    // Left as documented rather than guessed at: the behavior only differs
    // under legacy 8-bit-palette video modes, which no modern display uses,
    // and MFC's Default() semantics when called through a different
    // window's `this` than the one currently dispatching the message are
    // easy to model wrong without being able to observe it running.
    static_cast<void>(CFrameWnd::OnQueryNewPalette());
}

std::uint32_t C1MainFrame::realize_world_renderer_palette() {
    C1WindowsDocument* document =
        DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    return document == nullptr ? 0 : document->query_new_palette();
}

void C1MainFrame::invalidate_world_renderer_window() {
    C1WindowsDocument* document =
        DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document != nullptr) {
        document->invalidate_renderer_view();
    }
}

void C1MainFrame::forward_default_palette_changed(
    const void* palette_focus_window) {
    const CWnd* focus = static_cast<const CWnd*>(palette_focus_window);
    CFrameWnd::OnPaletteChanged(const_cast<CWnd*>(focus));
    // KNOWN DIVERGENCE, not yet fixed: same shape as
    // forward_default_query_new_palette above.  Native
    // CMainFrame::OnPaletteChanged (0x004218c0) additionally calls
    // CWnd::Default() on g_SFCView, unconditionally, whenever the focus
    // window isn't the frame itself -- independent of whether it goes on
    // to realize the palette.  Not replicated here for the same reason:
    // 8-bit-palette-only effect, and cross-window Default() semantics
    // this project can't currently observe running to confirm against.
}

bool C1MainFrame::palette_focus_is_this_frame(
    const void* palette_focus_window) const {
    return palette_focus_window == this;
}

bool C1MainFrame::palette_focus_is_sfc_view(
    const void* palette_focus_window) const {
    C1WindowsDocument* document =
        DYNAMIC_DOWNCAST(
            C1WindowsDocument,
            const_cast<C1MainFrame*>(this)->GetActiveDocument());
    return document != nullptr && document->palette_focus_is_view(
                                       static_cast<const CWnd*>(
                                           palette_focus_window));
}

bool C1MainFrame::palette_focus_is_world_renderer_owner(
    const void* /*palette_focus_window*/) const {
    // C1's renderer is owned by C1WindowsView; there is no separate native
    // palette-owner window in this executable boundary.
    return false;
}

BOOL C1MainFrame::OnQueryNewPalette() {
    return creatures1::application::query_new_main_frame_palette(*this) != 0
               ? TRUE
               : FALSE;
}

void C1MainFrame::OnPaletteChanged(CWnd* palette_focus_window) {
    creatures1::application::notify_main_frame_palette_changed(
        *this, palette_focus_window);
}

void C1MainFrame::OnGetMinMaxInfo(MINMAXINFO* min_max_info) {
    pending_min_max_info_ = min_max_info;
    creatures1::application::update_main_frame_min_max(
        *this, min_max_update_in_progress_);
    pending_min_max_info_ = nullptr;
}

void C1MainFrame::forward_default_min_max_info() {
    if (pending_min_max_info_ != nullptr) {
        CFrameWnd::OnGetMinMaxInfo(pending_min_max_info_);
    }
}

bool C1MainFrame::world_renderer_exists() const {
    C1WindowsDocument* document = DYNAMIC_DOWNCAST(
        C1WindowsDocument, const_cast<C1MainFrame*>(this)->GetActiveDocument());
    return document != nullptr && document->world_renderer_exists();
}

bool C1MainFrame::window_is_iconic() const {
    return IsIconic() != FALSE;
}

void C1MainFrame::OnInitMenuPopup(CMenu* popup_menu, UINT menu_index,
                                  BOOL system_menu) {
    if (system_menu || popup_menu == nullptr) {
        CFrameWnd::OnInitMenuPopup(popup_menu, menu_index, system_menu);
        return;
    }
    C1WindowsDocument* document =
        DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document != nullptr) {
        // Rebuild first so MFC's command-update pass sees the same filtered
        // entries and captions that the popup is about to display.  This
        // keeps the pregnancy marker and selected-creature checkmark live.
        document->rebuild_creature_selection_menu();
    }
    CFrameWnd::OnInitMenuPopup(popup_menu, menu_index, system_menu);
}

void C1MainFrame::OnSelectCreature(UINT command_id) {
    C1WindowsDocument* document =
        DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document != nullptr) {
        document->select_creature_by_menu_command(
            static_cast<int>(command_id));
    }
}

void C1MainFrame::OnFavouritePlace(UINT command_id) {
    C1WindowsDocument* document =
        DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    const std::optional<std::size_t> place =
        creatures1::application::favourite_place_for_command(command_id);
    if (document != nullptr && place.has_value()) {
        document->request_favourite_place(*place);
    }
}

void C1MainFrame::activate_frame_native(int show_command) {
    CFrameWnd::ActivateFrame(show_command);
}

void C1MainFrame::ActivateFrame(int show_command) {
    // Not native: the first showing restores a saved maximised window.
    if (!first_activation_done_) {
        first_activation_done_ = true;
        if (show_command != SW_HIDE && show_command != SW_MINIMIZE &&
            show_command != SW_SHOWMINIMIZED &&
            show_command != SW_SHOWMINNOACTIVE && saved_window_maximised()) {
            show_command = SW_SHOWMAXIMIZED;
        }
    }
    if (frame_policy_ == nullptr) {
        activate_frame_native(show_command);
        return;
    }
    frame_policy_->ActivateFrame(show_command);
}

void C1MainFrame::OnCameraTrackSelectedCreature() {
    C1WindowsView* view = active_c1_view(*this);
    if (view != nullptr) {
        view->toggle_camera_tracking();
    }
}

void C1MainFrame::OnInfiniteWorld() {
    C1WindowsView* view = active_c1_view(*this);
    if (view != nullptr) {
        view->toggle_infinite_world();
    }
}

void C1MainFrame::OnSmoothScrolling() {
    C1WindowsView* view = active_c1_view(*this);
    if (view != nullptr) {
        view->toggle_smooth_scrolling();
    }
}

void C1MainFrame::OnMuteSounds() {
    C1WindowsDocument* document =
        DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document != nullptr) {
        toggle_native_mute(*document);
    }
}

void C1MainFrame::OnInformativeCreaturesMenu() {
    C1WindowsDocument* document =
        DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document != nullptr && document->semantic_document_mutable() != nullptr) {
        document->semantic_document_mutable()->toggle_informative_selection_menu(
            *document);
    }
}

void C1MainFrame::OnVolume() {
    if (g_active_sound_manager == nullptr) {
        return;
    }
    if (volume_dialog_host_ == nullptr) {
        volume_dialog_host_ = std::make_unique<C1NativeVolumeDialogHost>(*this);
    }
    creatures1::application::show_volume_dialog(*volume_dialog_host_);
}

void C1MainFrame::OnLibreFixes() {
#if defined(LC_COMPAT_RUNTIME)
    creatures1::common::lab_trace(creatures1::common::LabTrace::timing,
                                  "OnLibreFixes: command handler entered");
    const bool spinning_top_repaired = LC_FIX(107);
    const bool female_boh_made = LC_FIX(130);
    creatures1::platform::show_fixes_dialog(this);
    if (LC_FIX(107) != spinning_top_repaired) {
        if (auto* document =
                DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument())) {
            document->reload_spinning_top();
        }
    }
    // The cached female "boh" is the one the row's old setting loaded.
    if (LC_FIX(130) != female_boh_made && g_active_sound_manager != nullptr) {
        g_active_sound_manager->forget_cached_sound(
            creatures1::sound::kFemaleBohSound);
    }
#else
    AfxMessageBox(
        _T("LibreFixes needs a build with the live fix toggles ")
        _T("(every shipped LibreCreatures exe has them)."),
        MB_OK | MB_ICONINFORMATION);
#endif
}

void C1MainFrame::OnWebConnect() {
    C1NativeWebpageShortcut platform;
    creatures1::application::open_webpage_url_shortcut(platform);
}

void C1MainFrame::OnAbout() {
    creatures1::common::lab_trace(creatures1::common::LabTrace::timing,
                                  "OnAbout: command handler entered");
    C1NativeVersionDialog dialog(this);
    creatures1::ui::show_version_dialog(dialog);
}

void C1MainFrame::OnUpdateCameraTrackSelectedCreature(
    CCmdUI* command_ui) {
    C1WindowsView* view = active_c1_view(*this);
    if (view == nullptr) {
        command_ui->Enable(FALSE);
        command_ui->SetCheck(FALSE);
        return;
    }
    command_ui->SetCheck(view->camera_tracks_selected_creature());
    command_ui->Enable(view->selected_creature_exists_for_command() &&
                       view->world_update_timer_is_running_for_command());
}

void C1MainFrame::OnUpdateInfiniteWorld(CCmdUI* command_ui) {
    C1WindowsView* view = active_c1_view(*this);
    if (view == nullptr) {
        command_ui->Enable(FALSE);
        command_ui->SetCheck(FALSE);
        return;
    }
    command_ui->SetCheck(view->infinite_world_enabled());
    command_ui->Enable(view->world_update_timer_is_running_for_command());
}

void C1MainFrame::OnUpdateSmoothScrolling(CCmdUI* command_ui) {
    C1WindowsView* view = active_c1_view(*this);
    if (view == nullptr) {
        command_ui->Enable(FALSE);
        command_ui->SetCheck(FALSE);
        return;
    }
    command_ui->SetCheck(view->smooth_scrolling_enabled());
    command_ui->Enable(TRUE);
}

namespace {

class DocumentCommandUi final
    : public creatures1::application::DocumentCommandUpdateHost {
public:
    explicit DocumentCommandUi(CCmdUI& command_ui) : command_ui_(command_ui) {}
    void set_checked(bool checked) override {
        command_ui_.SetCheck(checked ? 1 : 0);
    }
    void set_enabled(bool enabled) override {
        command_ui_.Enable(enabled ? TRUE : FALSE);
    }

private:
    CCmdUI& command_ui_;
};

} // namespace

void C1MainFrame::OnUpdateMuteSounds(CCmdUI* command_ui) {
    C1WindowsDocument* document =
        DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document == nullptr || document->semantic_document() == nullptr) {
        command_ui->SetCheck(FALSE);
        command_ui->Enable(FALSE);
        return;
    }
    DocumentCommandUi ui(*command_ui);
    document->semantic_document()->update_mute_menu(
        ui, document->world_timer_is_armed());
}

void C1MainFrame::OnUpdateInformativeCreaturesMenu(CCmdUI* command_ui) {
    C1WindowsDocument* document =
        DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document == nullptr || document->semantic_document() == nullptr) {
        command_ui->SetCheck(FALSE);
        command_ui->Enable(FALSE);
        return;
    }
    DocumentCommandUi ui(*command_ui);
    document->semantic_document()->update_informative_selection_menu(
        ui, document->world_timer_is_armed());
}

namespace {

// The world clock's pulse: often enough to draw the hand smoothly (the
// system timer rounds it to its own resolution, about 15.6 ms by default).
constexpr UINT_PTR kWorldPulseTimerId = 0x4e52;
constexpr UINT kWorldPulseIntervalMs = 10;
// Ticks one pulse may run to catch up after a stall, at normal speed (and
// that many times the world speed when faster); any further backlog is
// dropped, as WM_TIMER drops missed ticks.
constexpr int kWorldClockMaximumCatchUp = 3;
// The longest one pulse may spend stepping the world.
constexpr double kWorldPulseBudgetMs = 50.0;
// Not native: trace a single tick, or a whole pulse, that ran this long or
// more (LabTrace::timing) -- the budget above only caps how many catch-up
// ticks a pulse runs, not how long any one of them takes, and a single slow
// tick still holds up every other message the window's waiting on,
// including a menu command whose dialog then looks like it opened late.
constexpr double kSlowTickTraceThresholdMs = 20.0;

double performance_counter_ms() {
    static const double frequency = [] {
        LARGE_INTEGER value{};
        QueryPerformanceFrequency(&value);
        return static_cast<double>(value.QuadPart);
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * 1000.0 / frequency;
}

} // namespace

void C1MainFrame::set_world_clock(std::uint32_t interval_ms) {
    if (GetSafeHwnd() == nullptr) {
        return;
    }
    world_clock_interval_ms_ = interval_ms;
    world_clock_next_tick_ms_ = performance_counter_ms() + interval_ms;
    SetTimer(kWorldPulseTimerId, kWorldPulseIntervalMs, nullptr);
}

void C1MainFrame::stop_world_clock() {
    world_clock_interval_ms_ = 0;
    if (GetSafeHwnd() != nullptr) {
        KillTimer(kWorldPulseTimerId);
    }
}

void C1MainFrame::on_world_pulse() {
    // A tick that opens a message box pumps messages; its pulses must not
    // tick again underneath it.
    if (in_world_pulse_ || world_clock_interval_ms_ == 0 ||
        frame_policy_ == nullptr) {
        return;
    }
    in_world_pulse_ = true;
    // View > World speed divides the step; the interval itself (the
    // world's own, which CAOS and the save know) is left alone.
    int speed = 1;
    if (auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument())) {
        speed = document->world_speed();
    }
    const double step_ms = static_cast<double>(world_clock_interval_ms_) / speed;
    const double now = performance_counter_ms();
    int ticks = 0;
    while (world_clock_interval_ms_ != 0 && now >= world_clock_next_tick_ms_) {
        world_clock_next_tick_ms_ += step_ms;
        const double tick_start = performance_counter_ms();
        frame_policy_->OnTimer();
        const double tick_ms = performance_counter_ms() - tick_start;
        if (tick_ms >= kSlowTickTraceThresholdMs) {
            creatures1::common::lab_trace(
                creatures1::common::LabTrace::timing,
                "slow world tick: %.1fms (catch-up %d of %d, speed %d)",
                tick_ms, ticks + 1, kWorldClockMaximumCatchUp * speed, speed);
        }
        // A world too busy to keep up at this speed runs as fast as it
        // can, without starving the window of messages.
        if (++ticks == kWorldClockMaximumCatchUp * speed ||
            performance_counter_ms() - now > kWorldPulseBudgetMs) {
            if (now >= world_clock_next_tick_ms_) {
                world_clock_next_tick_ms_ = now + step_ms;
            }
            break;
        }
    }
    const double pulse_ms = performance_counter_ms() - now;
    if (pulse_ms >= kSlowTickTraceThresholdMs) {
        creatures1::common::lab_trace(
            creatures1::common::LabTrace::timing,
            "slow world pulse: %.1fms total over %d tick(s)", pulse_ms,
            ticks);
    }
    in_world_pulse_ = false;
    if (world_clock_interval_ms_ != 0) {
        if (auto* document =
                DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument())) {
            document->present_between_ticks();
        }
    }
}

void C1MainFrame::OnTimer(UINT_PTR timer_id) {
    if (timer_id == kWorldPulseTimerId) {
        on_world_pulse();
        return;
    }
    if (timer_id == 1 && frame_policy_ != nullptr) {
        frame_policy_->OnTimer();
    }
    CFrameWnd::OnTimer(timer_id);
}

IMPLEMENT_DYNCREATE(C1MainFrame, CFrameWnd)

void C1MainFrame::OnTipOfDay() {
    const std::string primary_directory =
        g_active_primary_directories != nullptr &&
                !g_active_primary_directories->paths[0].empty()
            ? g_active_primary_directories->paths[0]
            : current_directory_with_separator();
    C1TipDialogPlatform platform(primary_directory, this);
    creatures1::ui::show_startup_tip_dialog(platform);
}

} // namespace creatures1::platform

namespace {

// Adapts MFC's CCmdUI to the semantic CommandUi contract.
// The recovered update handlers enable the Log entries only while the world
// timer is running; that state belongs to the active document.
bool world_is_running(CFrameWnd& frame) {
    const auto* document = DYNAMIC_DOWNCAST(
        creatures1::platform::C1WindowsDocument, frame.GetActiveDocument());
    return document != nullptr && document->world_timer_is_armed();
}

// The burble flag lives in the same C1 user registry key the settings host
// reads, so the command can own it without reaching into the application.
class RegistryBurbleStore final
    : public creatures1::application::BurbleSettingStore {
public:
    bool burble_is_enabled() const override {
        HKEY key = nullptr;
        std::uint32_t value = 0;
        if (creatures1::platform::open_c1_secondary_registry(key, KEY_READ)) {
            creatures1::platform::read_registry_dword(key, "Burble", value);
            RegCloseKey(key);
        }
        return value != 0;
    }

    void set_burble_enabled(bool enabled) override {
        HKEY key = nullptr;
        if (creatures1::platform::open_c1_secondary_registry(key,
                                                             KEY_SET_VALUE)) {
            creatures1::platform::write_registry_dword(key, "Burble",
                                                       enabled ? 1u : 0u);
            RegCloseKey(key);
        }
    }
};

class FrameCommandUi final : public creatures1::application::CommandUi {
public:
    explicit FrameCommandUi(CCmdUI* command_ui) : command_ui_(command_ui) {}
    void set_enabled(bool enabled) override {
        command_ui_->Enable(enabled ? TRUE : FALSE);
    }
    void set_checked(bool checked) override {
        command_ui_->SetCheck(checked ? 1 : 0);
    }

private:
    CCmdUI* command_ui_;
};

} // namespace

namespace creatures1::platform {

void C1MainFrame::OnToggleDebugLogCategory(UINT command_id) {
    creatures1::application::toggle_debug_log_category(debug_log_state_,
                                                       command_id);
}

void C1MainFrame::OnUpdateToggleDebugLogCategory(CCmdUI* command_ui) {
    FrameCommandUi ui(command_ui);
    creatures1::application::update_debug_log_category_command(
        ui, debug_log_state_, command_ui->m_nID, world_is_running(*this));
}

void C1MainFrame::OnInstantVerbVocabulary() {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document == nullptr || frame_policy_ == nullptr) {
        return;
    }
    WindowsAgeCommandPlatform platform(*document);
    frame_policy_->OnAgeSelectedCreatureAndSeedWords(platform);
}

void C1MainFrame::OnInfectCurrentNorn() {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document == nullptr || document->world_runtime() == nullptr) {
        return;
    }
    WindowsInfectCreatureHost host(*document);
    creatures1::application::infect_selected_creature_with_random_bacterium(
        host);
}

void C1MainFrame::OnForceAgeing() {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document == nullptr) {
        return;
    }
    WindowsForceAgeHost host(*document);
    creatures1::application::force_age_selected_creature_one_stage(host);
}

void C1MainFrame::OnUpdateForceAgeing(CCmdUI* command_ui) {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    command_ui->Enable(document != nullptr &&
                       document->selected_creature() != nullptr);
}

void C1MainFrame::OnEuthanasia() {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document == nullptr) {
        return;
    }
    WindowsEuthanasiaHost host(*document);
    creatures1::application::request_euthanasia(host);
}

void C1MainFrame::OnImportCreature() {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document == nullptr) {
        return;
    }
    WindowsCreatureImportHost host(*document);
    creatures1::application::import_creature(host);
}

void C1MainFrame::OnExportCurrentCreature() {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document == nullptr) {
        return;
    }
    WindowsCreatureExportHost host(*document);
    creatures1::application::export_current_creature(host);
}

void C1MainFrame::OnUpdateExportCurrentCreature(CCmdUI* command_ui) {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    command_ui->Enable(document != nullptr &&
                       document->selected_creature() != nullptr);
}

void C1MainFrame::OnExportHeldEgg() {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document != nullptr) {
        export_held_egg(*document);
    }
}

void C1MainFrame::OnUpdateExportHeldEgg(CCmdUI* command_ui) {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    command_ui->Enable(document != nullptr && held_egg(*document) != nullptr);
}

void C1MainFrame::OnDumpRendererFrame() {
    char directory[MAX_PATH] = {};
    const DWORD length =
        GetEnvironmentVariableA("C1_FRAME_DUMP_DIR", directory, MAX_PATH);
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (length == 0 || length >= MAX_PATH || document == nullptr) {
        return;
    }
    std::string path(directory);
    if (path.back() != '\\' && path.back() != '/') {
        path.push_back('\\');
    }
    document->dump_renderer_frames(path);
}

void C1MainFrame::OnReportImageTiers() {
    char directory[MAX_PATH] = {};
    const DWORD length =
        GetEnvironmentVariableA("C1_FRAME_DUMP_DIR", directory, MAX_PATH);
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (length == 0 || length >= MAX_PATH || document == nullptr) {
        return;
    }
    std::string path(directory);
    if (path.back() != '\\' && path.back() != '/') {
        path.push_back('\\');
    }
    document->report_image_tiers(path + "tiers.txt");
}

void C1MainFrame::OnViewScale(UINT command_id) {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document == nullptr) {
        return;
    }
    if (command_id >= kViewZoomFirst && command_id <= kViewZoomFirst + 2) {
        document->set_world_zoom(static_cast<WorldZoom>(command_id - kViewZoomFirst));
    } else if (command_id >= kViewDetailFirst && command_id <= kViewDetailFirst + 2) {
        document->set_max_image_detail(
            static_cast<creatures1::display::ImageTier>(command_id -
                                                        kViewDetailFirst));
    } else if (command_id >= kViewEyeZoomFirst &&
               command_id <= kViewEyeZoomFirst + 1) {
        document->set_eye_view_zoom(static_cast<int>(command_id - kViewEyeZoomFirst) + 1);
    } else if (command_id == kViewEyeZoomAuto) {
        document->set_eye_view_zoom(0);
    }
}

void C1MainFrame::OnUpdateViewScale(CCmdUI* command_ui) {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    // Everything here is drawing done by SDL; the GDI view stays as it was.
    const bool available = document != nullptr && document->sdl_view_active();
    command_ui->Enable(available ? TRUE : FALSE);
    if (!available) {
        command_ui->SetRadio(FALSE);
        return;
    }
    const UINT id = command_ui->m_nID;
    bool selected = false;
    if (id >= kViewZoomFirst && id <= kViewZoomFirst + 2) {
        selected = static_cast<UINT>(document->world_zoom()) == id - kViewZoomFirst;
    } else if (id >= kViewDetailFirst && id <= kViewDetailFirst + 2) {
        selected = static_cast<UINT>(document->max_image_detail()) ==
                   id - kViewDetailFirst;
    } else if (id >= kViewEyeZoomFirst && id <= kViewEyeZoomFirst + 1) {
        selected = static_cast<UINT>(document->eye_view_zoom_setting()) ==
                   id - kViewEyeZoomFirst + 1;
    } else if (id == kViewEyeZoomAuto) {
        selected = document->eye_view_zoom_setting() == 0;
    }
    command_ui->SetRadio(selected ? TRUE : FALSE);
}

void C1MainFrame::OnSmoothMotion() {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document != nullptr) {
        document->set_smooth_motion(!document->smooth_motion());
    }
}

void C1MainFrame::OnUpdateSmoothMotion(CCmdUI* command_ui) {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    const bool available = document != nullptr && document->sdl_view_active();
    command_ui->Enable(available ? TRUE : FALSE);
    command_ui->SetCheck(available && document->smooth_motion() ? 1 : 0);
}

void C1MainFrame::OnShowRooms() {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document != nullptr) {
        document->set_show_rooms(!document->show_rooms());
    }
}

void C1MainFrame::OnUpdateShowRooms(CCmdUI* command_ui) {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    const bool available = document != nullptr && document->sdl_view_active();
    command_ui->Enable(available ? TRUE : FALSE);
    command_ui->SetCheck(available && document->show_rooms() ? 1 : 0);
}

void C1MainFrame::OnWorldSpeed(UINT command_id) {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document != nullptr) {
        document->set_world_speed(kWorldSpeeds[command_id - kWorldSpeedFirst]);
    }
}

void C1MainFrame::OnToolbarSize(UINT command_id) {
    HKEY key = nullptr;
    if (open_c1_secondary_registry(key, KEY_SET_VALUE)) {
        write_registry_dword(key, "ToolbarSize",
                             static_cast<std::uint32_t>(command_id -
                                                        kToolbarSizeFirst));
        RegCloseKey(key);
    }
}

void C1MainFrame::OnUpdateToolbarSize(CCmdUI* command_ui) {
    // Shows the stored choice, which the toolbar takes at the next start.
    command_ui->SetRadio(command_ui->m_nID - kToolbarSizeFirst ==
                                 toolbar_size_setting()
                             ? TRUE
                             : FALSE);
}

void C1MainFrame::OnKeepDisplayAwake() {
    const bool on = !keep_display_awake_setting();
    HKEY key = nullptr;
    if (open_c1_secondary_registry(key, KEY_SET_VALUE)) {
        write_registry_dword(key, "KeepDisplayAwake", on ? 1 : 0);
        RegCloseKey(key);
    }
    keep_display_awake(on);
}

void C1MainFrame::OnUpdateKeepDisplayAwake(CCmdUI* command_ui) {
    command_ui->SetCheck(keep_display_awake_setting() ? 1 : 0);
}

void C1MainFrame::OnSysCommand(UINT command, LPARAM parameter) {
    // Windows asks the active window before it starts the screen saver, and
    // documents that SetThreadExecutionState does not stop it.
    if ((command & 0xfff0) == SC_SCREENSAVE && keep_display_awake_setting()) {
        return;
    }
    CFrameWnd::OnSysCommand(command, parameter);
}

void C1MainFrame::OnUpdateWorldSpeed(CCmdUI* command_ui) {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    command_ui->Enable(document != nullptr ? TRUE : FALSE);
    command_ui->SetRadio(document != nullptr &&
                                 document->world_speed() ==
                                     kWorldSpeeds[command_ui->m_nID - kWorldSpeedFirst]
                             ? TRUE
                             : FALSE);
}

void C1MainFrame::OnImportEgg() {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document != nullptr) {
        import_egg(*document);
    }
}

namespace {

void create_generated_norn(
    C1WindowsDocument* document,
    creatures1::creatures::CreatureConstructionSex construction_sex) {
    if (document == nullptr) {
        return;
    }
    WindowsGeneratedCreatureHost host(*document);
    creatures1::application::create_and_select_generated_creature(
        host, construction_sex);
}

} // namespace

void C1MainFrame::OnCreateMaleNorn() {
    create_generated_norn(
        DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument()),
        creatures1::creatures::CreatureConstructionSex::male);
}

void C1MainFrame::OnCreateFemaleNorn() {
    create_generated_norn(
        DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument()),
        creatures1::creatures::CreatureConstructionSex::female);
}

void C1MainFrame::OnMuteCreatureVoices() {
    // Creature::Speak @ 0040b5f0 gates the whole Voice path on the burble
    // setting, so muting creature voices is that setting turned off.  The
    // Testing menu exposes the same flag positively at 32786; this Options
    // entry is its inverse, and the port keeps one stored value.
    RegistryBurbleStore store;
    creatures1::application::toggle_burble_setting(store);
}

void C1MainFrame::OnUpdateMuteCreatureVoices(CCmdUI* command_ui) {
    RegistryBurbleStore store;
    command_ui->SetCheck(store.burble_is_enabled() ? 0 : 1);
}

void C1MainFrame::OnAddFavouritePlace() {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document != nullptr) {
        document->add_favourite_place_from_viewport();
    }
}

// SFCDoc's update handlers @00435460 and @00435be0 (Document's
// can_add_favourite_place / can_remove_favourite_place).
void C1MainFrame::OnUpdateAddFavouritePlace(CCmdUI* command_ui) {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    const creatures1::application::Document* semantic =
        document != nullptr ? document->semantic_document() : nullptr;
    command_ui->Enable(semantic != nullptr &&
                       semantic->can_add_favourite_place(world_is_running(*this)));
}

void C1MainFrame::OnUpdateRemoveFavouritePlace(CCmdUI* command_ui) {
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    const creatures1::application::Document* semantic =
        document != nullptr ? document->semantic_document() : nullptr;
    command_ui->Enable(semantic != nullptr &&
                       semantic->can_remove_favourite_place(world_is_running(*this)));
}

void C1MainFrame::OnRemoveFavouritePlace() {
    // show_remove_favourite_place_dialog @ the recovered application policy is
    // a single host call; dialog 143 lists the stored places and returns the
    // one to drop.
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document == nullptr) {
        return;
    }
    C1RemoveFavouritePlaceDialog dialog(*document);
    if (dialog.DoModal() == IDOK && dialog.removed_index() >= 0) {
        document->remove_favourite_place_at(
            static_cast<std::size_t>(dialog.removed_index()));
    }
}

void C1MainFrame::OnShowCaosConsole() {
    // ShowCAOSConsoleDialog @ 00434d20.  The singleton decision is recovered
    // application policy, so it runs there rather than being repeated here.
    creatures1::application::show_caos_console_dialog(*this);
}

void C1MainFrame::OnUpdateShowCaosConsole(CCmdUI* command_ui) {
    command_ui->SetCheck(caos_console_exists() ? 1 : 0);
}

void C1MainFrame::OnShowDebugConsole() {
    // EnsureDebugConsoleDialog @ 00434ac0: the dialog is a singleton, so an
    // existing one is re-shown rather than replaced.
    ensure_debug_console_dialog();
    C1DebugConsoleDialog* console = active_debug_console();
    if (console != nullptr) {
        console->set_debug_log_state(&debug_log_state_);
    }
}

void C1MainFrame::OnUpdateShowDebugConsole(CCmdUI* command_ui) {
    // OnUpdateShowDebugConsole @ 00434ce0.
    command_ui->SetCheck(active_debug_console() != nullptr ? 1 : 0);
}

void C1MainFrame::OnToggleEyeView() {
    // ToggleEyeView @ 00432140.  The native holds the eye view in a process
    // global; the port hangs it off the document that owns the world.
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    if (document != nullptr) {
        creatures1::application::toggle_eye_view(*document);
    }
}

void C1MainFrame::OnUpdateToggleEyeView(CCmdUI* command_ui) {
    // OnUpdateToggleEyeView @ 004322d0: enabled while a living creature is
    // selected and the world is running, checked while the view exists.
    auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument, GetActiveDocument());
    FrameCommandUi ui(command_ui);
    const creatures1::creatures::Creature* creature =
        document == nullptr ? nullptr : document->selected_creature();
    const bool alive =
        creature != nullptr &&
        creature->life_state() == creatures1::creatures::CreatureLifeState::alive;
    creatures1::application::update_eye_view_command(
        ui, alive, world_is_running(*this),
        document != nullptr && document->eye_view_exists());
}

void C1MainFrame::OnToggleCreaturesBurble() {
    RegistryBurbleStore store;
    creatures1::application::toggle_burble_setting(store);
}

void C1MainFrame::OnUpdateToggleCreaturesBurble(CCmdUI* command_ui) {
    RegistryBurbleStore store;
    FrameCommandUi ui(command_ui);
    // The recovered Testing entry is checked when burble is OFF.
    creatures1::application::update_burble_command(
        ui, store.burble_is_enabled(), world_is_running(*this));
}

void C1MainFrame::OnToggleDebugLogging() {
    creatures1::application::toggle_debug_logging(debug_log_state_);
}

void C1MainFrame::OnUpdateToggleDebugLogging(CCmdUI* command_ui) {
    FrameCommandUi ui(command_ui);
    creatures1::application::update_debug_logging_command(
        ui, debug_log_state_, world_is_running(*this));
}


namespace {

// CMainFrame::ToggleEmbeddedKitToolForCommand @ 0x00421670 and
// CMainFrame::OnUpdateEmbeddedKitToolCommand @ 0x004216d0.  Both policies
// already live in application/main_frame.cpp; these carry the frame's own
// per-tool records, the MaxKits registry value and the CCmdUI across to them.
//
// "Running" is the first word of the per-tool record at 0x1cc + index*0xb4 --
// the tool's COleDispatchDriver::m_lpDispatch.
class FrameEmbeddedKitToggle final
    : public creatures1::application::MainFrameEmbeddedKitTogglePlatform {
public:
    explicit FrameEmbeddedKitToggle(C1MainFrame& frame) : frame_(frame) {}

    bool embedded_kit_is_running(std::size_t tool_index) const override {
        return frame_.embedded_kit_dispatch(tool_index).m_lpDispatch !=
               nullptr;
    }

    void execute_embedded_kit_tool(std::size_t tool_index) override {
        WindowsEmbeddedKitHost host(frame_);
        creatures1::application::execute_embedded_kit_tool(host, tool_index);
    }

    void shutdown_embedded_kit_tool(std::size_t tool_index) override {
        WindowsEmbeddedKitHost host(frame_);
        creatures1::application::shutdown_embedded_kit_tool(
            host, tool_index, frame_.active_embedded_tool_count());
    }

    void flush_funeral_kit_document_state() override {
        C1WindowsDocument* document =
            DYNAMIC_DOWNCAST(C1WindowsDocument, frame_.GetActiveDocument());
        if (document != nullptr) {
            document->flush_funeral_state();
        }
    }

    void invalidate_main_toolbar() override {
        frame_.invalidate_main_toolbar();
    }

private:
    C1MainFrame& frame_;
};

class FrameEmbeddedKitUpdate final
    : public creatures1::application::MainFrameEmbeddedKitUpdatePlatform {
public:
    FrameEmbeddedKitUpdate(C1MainFrame& frame, CCmdUI& command_ui)
        : frame_(frame), command_ui_(command_ui) {}

    bool embedded_kit_is_running(std::size_t tool_index) const override {
        return frame_.embedded_kit_dispatch(tool_index).m_lpDispatch !=
               nullptr;
    }

    void set_command_checked(bool checked) override {
        command_ui_.SetCheck(checked ? 1 : 0);
    }

    void set_command_enabled(bool enabled) override {
        command_ui_.Enable(enabled ? TRUE : FALSE);
    }

    std::size_t ensure_max_embedded_kit_count() override {
        // The native caches this in a global and writes the default back when
        // the value is absent, so the registry is read once per run.
        static std::uint32_t cached_max_kits = 0;
        if (cached_max_kits != 0) {
            return cached_max_kits;
        }
        HKEY key = nullptr;
        std::uint32_t value = 0;
        if (open_c1_secondary_registry(key, KEY_READ | KEY_SET_VALUE)) {
            if (!read_registry_dword(key, "MaxKits", value) || value == 0) {
                value = 4;
                write_registry_dword(key, "MaxKits", value);
            }
            RegCloseKey(key);
        }
        cached_max_kits = value == 0 ? 4 : value;
        return cached_max_kits;
    }

    std::size_t active_embedded_kit_count() const override {
        const int count = frame_.active_embedded_tool_count();
        return count < 0 ? 0 : static_cast<std::size_t>(count);
    }

    bool world_update_is_running() const override {
        C1WindowsView* view = active_c1_view(frame_);
        return view != nullptr &&
               view->world_update_timer_is_running_for_command();
    }

    std::size_t selected_creature_count() const override {
        // g_creature_selection_array.m_nSize, which is NOT the creature
        // registry.  Native keeps two lists: g_creature_registry holds every
        // creature, and g_creature_selection_array holds only the
        // tick-enabled ones, rebuilt by RebuildCreatureSelectionMenu
        // @0x00422250.  CMainFrame::OnUpdateEmbeddedKitToolCommand
        // @0x004216d0 reads the selection count at 0x004217a0 -- the same
        // array SelectCreatureByMenuIndex @0x00433920 and the `getb ovvd`
        // walk index.  Returning the registry count here over-counts by
        // every creature that is not tick-enabled, so the hatchery gates
        // itself off against MaxNorns too early.
        C1WindowsDocument* document =
            DYNAMIC_DOWNCAST(C1WindowsDocument, frame_.GetActiveDocument());
        return document == nullptr ? 0 : document->selected_creature_count();
    }

    std::size_t max_norn_count() const override {
        C1WindowsDocument* document =
            DYNAMIC_DOWNCAST(C1WindowsDocument, frame_.GetActiveDocument());
        return document == nullptr
                   ? 0
                   : static_cast<std::size_t>(document->max_norns_setting());
    }

    bool injector_allows_without_subject() const override {
        HKEY key = nullptr;
        DWORD value = 0;
        DWORD size = sizeof(value);
        if (RegOpenKeyExA(HKEY_CURRENT_USER,
                          "SOFTWARE\\Gameware Development\\Creatures\\"
                          "Injector Kit\\2.0",
                          0, KEY_READ, &key) != ERROR_SUCCESS) {
            return false;
        }
        const LSTATUS status =
            RegQueryValueExA(key, "AllowWithoutSubject", nullptr, nullptr,
                             reinterpret_cast<LPBYTE>(&value), &size);
        RegCloseKey(key);
        return status == ERROR_SUCCESS && value != 0;
    }

    bool selected_creature_is_alive() const override {
        C1WindowsDocument* document =
            DYNAMIC_DOWNCAST(C1WindowsDocument, frame_.GetActiveDocument());
        if (document == nullptr) {
            return false;
        }
        const creatures1::creatures::Creature* creature =
            document->selected_creature();
        return creature != nullptr && creature->death_state() == 0;
    }

private:
    C1MainFrame& frame_;
    CCmdUI& command_ui_;
};

} // namespace

void C1MainFrame::OnEmbeddedKitTool(UINT command_id) {
    FrameEmbeddedKitToggle platform(*this);
    creatures1::application::toggle_embedded_kit_tool(
        platform, static_cast<std::uint32_t>(command_id));
}

void C1MainFrame::OnUpdateEmbeddedKitTool(CCmdUI* command_ui) {
    if (command_ui == nullptr) {
        return;
    }
    FrameEmbeddedKitUpdate platform(*this, *command_ui);
    creatures1::application::update_embedded_kit_tool_command(
        platform, static_cast<std::uint32_t>(command_ui->m_nID));
}


} // namespace creatures1::platform
