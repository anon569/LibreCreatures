#include "world_in_use.hpp"
#include "../common/compat.hpp"
#include "../common/fix_catalog.hpp"
#include <cstdio>
#include "windows_sfc_ole_host.hpp"
#include "windows_macro_host.hpp"
#include "windows_shell.hpp"
#include "windows_dde_host.hpp"

#include <cstdlib>
#include <functional>
#include <cstring>
#include <fstream>
#include <vector>

namespace creatures1::platform {

C1NativeVolumeDialogHost::C1NativeVolumeDialogHost(CWnd& owner) : owner_(owner) {}


bool C1NativeVolumeDialogHost::volume_dialog_exists() const {
    return dialog_ != nullptr && dialog_->GetSafeHwnd() != nullptr;
}

bool C1NativeVolumeDialogHost::create_volume_dialog() {
    if (volume_dialog_exists()) {
        return true;
    }
    dialog_ = std::make_unique<C1NativeVolumeDialog>(&owner_);
    if (!dialog_->Create(MAKEINTRESOURCEA(147), &owner_)) {
        dialog_.reset();
        return false;
    }
    return true;
}

void C1NativeVolumeDialogHost::discard_failed_volume_dialog() { dialog_.reset(); }


void C1NativeVolumeDialogHost::show_volume_dialog() {
    if (volume_dialog_exists()) {
        dialog_->ShowWindow(SW_SHOW);
    }
}

void C1NativeVolumeDialogHost::bring_volume_dialog_to_front() {
    if (volume_dialog_exists()) {
        dialog_->SetForegroundWindow();
    }
}

C1NativeMuteControl::C1NativeMuteControl(C1WindowsDocument& document) : document_(document) {}


bool C1NativeMuteControl::mute_is_enabled() const {
    const creatures1::application::Document* semantic =
        document_.semantic_document();
    return semantic != nullptr && semantic->mute_setting;
}

void C1NativeMuteControl::set_mute_enabled(bool enabled) {
    creatures1::application::Document* semantic =
        document_.semantic_document_mutable();
    if (semantic != nullptr) {
        semantic->mute_setting = enabled;
    }
}

void C1NativeMuteControl::stop_all_sounds() {
    if (LC_FIX(62)) {  // original-bugs.md row 62
        document_.release_all_object_sound_channels();
    }
    if (g_active_sound_manager != nullptr) {
        g_active_sound_manager->stop_all_sounds();
    }
}

void C1NativeMuteControl::persist_mute_enabled(bool enabled) {
    HKEY registry_key = nullptr;
    if (open_c1_secondary_registry(registry_key, KEY_SET_VALUE)) {
        write_registry_dword(registry_key, "Mute", enabled ? 1u : 0u);
        RegCloseKey(registry_key);
    }
}

C1StartupHost::C1StartupHost( creatures1::application::SfcAppState& app_state) : app_state_(app_state) {
    g_active_primary_directories = &primary_directories_;
    g_active_app_state = &app_state_;
}

C1StartupHost::~C1StartupHost() {
    if (g_active_world_save_path == &world_save_path_) {
        g_active_world_save_path = nullptr;
    }
    if (g_active_classifier_names == &classifier_names_) {
        g_active_classifier_names = nullptr;
    }
    if (g_active_primary_directories == &primary_directories_) {
        g_active_primary_directories = nullptr;
    }
    if (g_active_secondary_directories == &secondary_directories_) {
        g_active_secondary_directories = nullptr;
    }
    if (g_active_app_state == &app_state_) {
        g_active_app_state = nullptr;
    }
}

bool C1StartupHost::initialize_ole() {
    return AfxOleInit() != FALSE;
}

void C1StartupHost::report_ole_initialization_failure() {
    ::MessageBoxA(nullptr, "Creatures could not initialize OLE.",
                  "Creatures", MB_OK | MB_ICONERROR);
}

void C1StartupHost::load_standard_profile_settings() {
    // InitInstance @ 0043e1d0 loads profile settings as part of the startup
    // sequence, not before it.  The concrete application installs the hook
    // because CWinApp::LoadStdProfileSettings is protected.
    if (profile_settings_loader_) {
        profile_settings_loader_();
    }
}

void C1StartupHost::install_document_template() {
    CWinApp* application = AfxGetApp();
    if (application == nullptr || document_template_ != nullptr) {
        return;
    }

    // This is the native MFC shell described by the recovered
    // SFCApp::InitInstance.  C1's clean Document remains the semantic
    // owner; these three classes only satisfy MFC's document-template
    // and OLE construction ABI at the executable boundary.
    document_template_ = new CSingleDocTemplate(
        128, RUNTIME_CLASS(C1WindowsDocument), RUNTIME_CLASS(C1MainFrame),
        RUNTIME_CLASS(C1WindowsView));
    application->AddDocTemplate(document_template_);
}

void C1StartupHost::connect_document_template_server() {
    if (document_template_ != nullptr) {
        document_server_.ConnectTemplate(kSfcDocumentClsid,
                                          document_template_, TRUE, FALSE);
    }
}

bool C1StartupHost::load_resource_directories( bool secondary, SfcAppResourceDirectories& directories) {
    directories.paths.fill({});

    HKEY registry_key = nullptr;
    const bool opened = secondary
                            ? open_c1_secondary_registry(
                                  registry_key, KEY_READ | KEY_SET_VALUE)
                            : open_c1_primary_registry(registry_key);
    if (opened) {
        for (std::size_t index = 0; index < kResourceDirectoryCount;
             ++index) {
            if (!read_registry_string(registry_key,
                                      kResourceDirectoryValueNames[index],
                                      directories.paths[index])) {
                // SFCApp::InitInstance @ 0043e1d0 writes a blank REG_SZ
                // when a path is absent and continues with the blank.  It
                // does so for both keys, but OpenCreaturesRegistryKeys
                // @ 0042f360 opens the HKLM key KEY_READ (0x20019), so the
                // HKLM write always fails, even with administrator rights.
                // Only the HKCU write can take effect.
                if (secondary) {
                    write_empty_registry_string(
                        registry_key,
                        kResourceDirectoryValueNames[index]);
                }
                directories.paths[index].clear();
            }
        }
        RegCloseKey(registry_key);
    } else {
        // A clean-room install may not have run the original installer.
        // Keep the recovered fallback useful while retaining the native
        // registry schema whenever it exists.
        const std::string directory = current_directory_with_separator();
        if (directory.empty()) {
            return false;
        }
        for (std::string& path : directories.paths) {
            path = directory;
        }
    }

    // SFCApp changes the process current directory to each set's Main
    // Directory, blank or not; a failure shows 0xef32 and startup goes on.
    // Native stores all eight paths either way, so a bad Main Directory is
    // kept and still used (World.sfc, the uninstall string).
    if (!secondary) {
        primary_directories_ = directories;
    } else {
        secondary_directories_ = directories;
        g_active_secondary_directories = &secondary_directories_;
    }
    return SetCurrentDirectoryA(directories.paths[0].c_str()) != FALSE;
}

void C1StartupHost::report_resource_directory_failure() {
    // InitInstance @ 0043e1d0 shows string resource 0xef32 when the main
    // directory cannot be made current: "Creatures could not locate its Main
    // Directory from the registry. The registry maybe corrupt. Using current
    // directory instead."  Startup continues, which is why the earlier note
    // here mistook the fallback for silence.
    CStringA message;
    message.LoadStringA(0xef32);
    AfxMessageBox(message.GetString(), MB_OK, 0);
}

void C1StartupHost::read_text_lines(std::string_view path, std::vector<std::string>& lines) const {
    lines.clear();
    HANDLE file = CreateFileA(std::string(path).c_str(), GENERIC_READ,
                              FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }

    std::string contents;
    std::array<char, 4096> buffer{};
    DWORD bytes_read = 0;
    while (ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()),
                    &bytes_read, nullptr) && bytes_read != 0) {
        contents.append(buffer.data(), bytes_read);
    }
    CloseHandle(file);

    std::size_t line_start = 0;
    while (line_start <= contents.size()) {
        const std::size_t line_end = contents.find_first_of("\r\n",
                                                             line_start);
        if (line_end == std::string::npos) {
            if (line_start < contents.size()) {
                lines.emplace_back(contents.substr(line_start));
            }
            break;
        }
        lines.emplace_back(contents.substr(line_start,
                                           line_end - line_start));
        line_start = line_end + 1;
        if (line_start < contents.size() &&
            contents[line_start - 1] == '\r' &&
            contents[line_start] == '\n') {
            ++line_start;
        }
    }
}

void C1StartupHost::publish_classifier_name(std::string_view key,
                                            std::string_view display_name) {
    // The native writes g_classifier_name_map here; ResolveClassifierDisplayName
    // @ 00439310 reads it back with the same "family, genus, species" key that
    // load_sfc_app_classifier_names builds.
    classifier_names_[std::string(key)] = std::string(display_name);
    g_active_classifier_names = &classifier_names_;
}


void C1StartupHost::set_world_save_path(std::string_view path) {
    world_save_path_ = path;
    g_active_world_save_path = &world_save_path_;
}

void C1StartupHost::publish_uninstall_command(std::string_view path) {
    HKEY uninstall_key = nullptr;
    constexpr char uninstall_path[] =
        "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\"
        "CreaturesDeinstKey";
    // The 32-bit view, where the 32-bit installer wrote the key.
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, uninstall_path, 0,
                      KEY_SET_VALUE | KEY_WOW64_32KEY,
                      &uninstall_key) != ERROR_SUCCESS) {
        return;
    }
    const std::string command(path);
    RegSetValueExA(uninstall_key, "UninstallString", 0, REG_SZ,
                   reinterpret_cast<const BYTE*>(command.c_str()),
                   static_cast<DWORD>(command.size() + 1));
    RegCloseKey(uninstall_key);
}

SfcAppCommandLineMode C1StartupHost::parse_command_line() {
    const char* command_line = GetCommandLineA();
    const std::string_view arguments = command_line == nullptr
                                           ? std::string_view{}
                                           : std::string_view(command_line);
    return {
        command_line_contains(arguments, "/embedding"),
        command_line_contains(arguments, "/automation"),
    };
}

void C1StartupHost::update_document_server_registry() {
    // SFCApp::InitInstance @ 0x0043e1d0 calls UpdateRegistry((OLE_APPTYPE)3,
    // 0, 0, 1) -- OAT_DISPATCH_OBJECT.  Registering as OAT_INPLACE_SERVER
    // instead adds the embedding shape the native never writes: an
    // Insertable key and a protocol\StdFileEditing verb table.
    document_server_.UpdateRegistry(OAT_DISPATCH_OBJECT);
}

void C1StartupHost::update_ole_factory_registry() {
    // The SFC.OLE factory has to exist before either registry sweep sees it;
    // the native build gets that from a CRT static initialiser.
    register_sfc_ole_object_factory();
    COleObjectFactory::UpdateRegistryAll(TRUE);

    // UpdateRegistryAll files this executable under InprocServer32, so COM
    // looks for a DllGetClassObject that an .exe does not export and
    // CoCreateInstance answers REGDB_E_CLASSNOTREG -- which is every external
    // kit's first call.  An out-of-process server belongs under
    // LocalServer32; write it, and drop the in-process key that cannot work.
    HKEY clsid_key = nullptr;
    if (RegCreateKeyExA(
            HKEY_CLASSES_ROOT,
            "CLSID\\{77C733E1-6797-11CF-BBF2-0020AF71E433}\\LocalServer32",
            0, nullptr, 0, KEY_SET_VALUE, nullptr, &clsid_key, nullptr) ==
        ERROR_SUCCESS) {
        write_sfc_local_server_path(clsid_key);
        RegCloseKey(clsid_key);
        delete_own_sfc_inproc_server_registration();
    }
#if defined(_WIN64)
    // Not native: 32-bit kits read the 32-bit registry view, which a 64-bit
    // program does not write by default (docs/64-bit.md).
    if (RegCreateKeyExA(
            HKEY_CLASSES_ROOT,
            "CLSID\\{77C733E1-6797-11CF-BBF2-0020AF71E433}\\LocalServer32",
            0, nullptr, 0, KEY_SET_VALUE | KEY_WOW64_32KEY, nullptr,
            &clsid_key, nullptr) == ERROR_SUCCESS) {
        write_sfc_local_server_path(clsid_key);
        RegCloseKey(clsid_key);
    }
#endif
}

void C1StartupHost::write_sfc_local_server_path(HKEY clsid_key) {
    char module_path[MAX_PATH]{};
    if (GetModuleFileNameA(nullptr, module_path, MAX_PATH) != 0) {
        const std::string quoted = std::string("\"") + module_path + "\"";
        RegSetValueExA(clsid_key, nullptr, 0, REG_SZ,
                       reinterpret_cast<const BYTE*>(quoted.c_str()),
                       static_cast<DWORD>(quoted.size() + 1));
    }
}

void C1StartupHost::delete_own_sfc_inproc_server_registration() {
    // Only the key UpdateRegistryAll just wrote -- this executable -- may be
    // removed.  On a Community Edition install OLEKitProxy.dll registers
    // itself here so that a kit launched under Wine gets the in-process proxy
    // that forwards SFC.OLE to the running game over its pipe; deleting that
    // registration unconditionally left every kit's CreateDispatch("SFC.OLE")
    // failing with an empty COleException.
    static const char* const inproc_key =
        "CLSID\\{77C733E1-6797-11CF-BBF2-0020AF71E433}\\InprocServer32";

    HKEY key = nullptr;
    if (RegOpenKeyExA(HKEY_CLASSES_ROOT, inproc_key, 0, KEY_QUERY_VALUE,
                      &key) != ERROR_SUCCESS) {
        return;
    }
    char registered[MAX_PATH]{};
    DWORD size = sizeof(registered);
    DWORD type = 0;
    const LONG read = RegQueryValueExA(key, nullptr, nullptr, &type,
                                       reinterpret_cast<BYTE*>(registered),
                                       &size);
    RegCloseKey(key);
    if (read != ERROR_SUCCESS || type != REG_SZ) {
        return;
    }

    char module_path[MAX_PATH]{};
    if (GetModuleFileNameA(nullptr, module_path, MAX_PATH) == 0) {
        return;
    }
    std::string value(registered);
    if (!value.empty() && value.front() == '"' && value.back() == '"') {
        value = value.substr(1, value.size() - 2);
    }
    if (_stricmp(value.c_str(), module_path) == 0) {
        RegDeleteKeyA(HKEY_CLASSES_ROOT, inproc_key);
    }
}

void C1StartupHost::write_patch_registry_metadata(
    const SfcAppPatchMetadata& metadata) {
    // Recovered SFCApp::InitInstance @ 0043e1d0 opens the "Patch" subkey of the
    // Creatures registry key and writes three REG_SZ values: "P&G" carries the
    // product message, "Build ID" the version, "Build type" the build.  The
    // native builds its version with snprintf("%s.%s", "1.0", "5"); the clean
    // policy supplies the same string already joined.
    HKEY patch_key = nullptr;
    if (RegCreateKeyExA(HKEY_CURRENT_USER,
                        (std::string(kC1UserRegistryPath) + "\\Patch").c_str(),
                        0, nullptr, 0, KEY_SET_VALUE, nullptr, &patch_key,
                        nullptr) != ERROR_SUCCESS) {
        return;
    }

    const auto write = [patch_key](const char* name, std::string_view value) {
        const std::string text(value);
        RegSetValueExA(patch_key, name, 0, REG_SZ,
                       reinterpret_cast<const BYTE*>(text.c_str()),
                       static_cast<DWORD>(text.size() + 1));
    };
    write("P&G", metadata.product_message);
    write("Build ID", metadata.build_id);
    write("Build type", metadata.build_type);
    RegCloseKey(patch_key);
}


void C1StartupHost::delete_autorun_registration() {
    // The recovered startup removes the installer's auto-run key outright:
    // RegDeleteKeyA(HKEY_LOCAL_MACHINE,
    //               "Software\\Gameware Development\\CreaturesAutoRun").
    // In the 32-bit view, where the 32-bit installer wrote it.
    RegDeleteKeyExA(HKEY_LOCAL_MACHINE,
                    "Software\\Gameware Development\\CreaturesAutoRun",
                    KEY_WOW64_32KEY, 0);
}


void C1StartupHost::register_ole_factories() {
    register_sfc_ole_object_factory();
    COleObjectFactory::RegisterAll();
}

#if defined(LC_COMPAT_RUNTIME)

// Beside the running exe, like the kits' own per-process files.
std::string fix_config_path() {
    char module_path[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, module_path, MAX_PATH);
    std::string path(module_path);
    const std::size_t separator = path.find_last_of('\\');
    path = separator == std::string::npos ? std::string()
                                          : path.substr(0, separator + 1);
    return path + "librefixes.ini";
}

// Writes every catalog row's *current* compat_fixed() value: the first-run
// default (set into memory before this is called) or whatever the dialog
// or the file just set.  Always rewriting from the live state is what lets
// a stale or hand-edited file self-heal -- a row an older LibreCreatures
// did not know about is simply not written; a new row appears with its
// recommended default the first time a current build runs.
void write_fix_config(const std::string& path) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return;
    }
    file << "; librefixes.ini -- LibreCreatures' switchable fixes for "
            "defects in the original game.\n"
            "; 1 runs the fix, 0 runs the original (native) behaviour.  A "
            "row whose fix can\n"
            "; run more than one way lists the numbers it takes; 1 is the "
            "recommended way.\n"
            "; Options > LibreFixes in the game changes these and rewrites "
            "this file; so does\n"
            "; hand-editing it and restarting.  docs/original-bugs.md has "
            "the full story on each\n"
            "; row.  A row this build does not know is left alone; a row "
            "missing here is added\n"
            "; back at its recommended default.\n"
            "[Fixes]\n";
    for (std::size_t i = 0; i < creatures1::common::kFixCatalogSize; ++i) {
        const creatures1::common::FixCatalogEntry& entry =
            creatures1::common::kFixCatalog[i];
        file << "; " << entry.row << ": " << entry.label << " ("
             << entry.category << ")\n";
        // A row with choices stores the one in use instead of 1, and says
        // what each number means.
        for (std::size_t c = 0; c < entry.choice_count; ++c) {
            file << ";   " << entry.choices[c].value << " = "
                 << entry.choices[c].name << ": "
                 << entry.choices[c].description << "\n";
        }
        const bool fixed = creatures1::common::compat_fixed(entry.row);
        file << "Row" << entry.row << "="
             << (!fixed ? 0
                 : entry.choice_count > 0
                     ? creatures1::common::compat_choice(entry.row)
                     : 1)
             << "\n";
    }
}

namespace {

// "Row<N>=<0|1>", or for a row with choices "Row<N>=<0|choice>" (a number
// that is not one of its choices runs the recommended one); everything else
// (comments, the section header, a row this build's catalog does not have)
// is ignored.
void read_fix_config(const std::string& path, std::vector<bool>& seen) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return;
    }
    std::string line;
    while (std::getline(file, line)) {
        if (line.size() < 4 || line.compare(0, 3, "Row") != 0) {
            continue;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string::npos) {
            continue;
        }
        const int row = std::atoi(line.c_str() + 3);
        const creatures1::common::FixCatalogEntry* entry =
            creatures1::common::find_fix_catalog_entry(row);
        if (entry == nullptr) {
            continue;
        }
        const int value = std::atoi(line.c_str() + equals + 1);
        creatures1::common::set_compat_fixed(row, value != 0);
        if (entry->choice_count > 0) {
            const bool known =
                creatures1::common::find_fix_choice(*entry, value) != nullptr;
            creatures1::common::set_compat_choice(row, known ? value : 1);
        }
        seen[static_cast<std::size_t>(row)] = true;
    }
}

} // namespace

#endif // LC_COMPAT_RUNTIME

void C1StartupHost::load_fix_config() {
#if defined(LC_COMPAT_RUNTIME)
    const std::string path = fix_config_path();
    std::ifstream exists(path, std::ios::binary);
    bool missing_any = false;
    if (!exists) {
        // First run (or a deleted file): every row at its recommended
        // default, off where the fix changes simulated behaviour.
        for (std::size_t i = 0; i < creatures1::common::kFixCatalogSize; ++i) {
            const creatures1::common::FixCatalogEntry& entry =
                creatures1::common::kFixCatalog[i];
            creatures1::common::set_compat_fixed(
                entry.row,
                creatures1::common::fix_tier_default_fixed(entry.tier));
        }
        missing_any = true;
    } else {
        exists.close();
        // A row the file has: whatever it says.  A row the file lacks (an
        // older file, before this row existed): its own recommended
        // default.  Indices 0 and >=128 are never used (see compat.cpp's
        // kRowLimit).
        std::vector<bool> seen(128, false);
        read_fix_config(path, seen);
        for (std::size_t i = 0; i < creatures1::common::kFixCatalogSize; ++i) {
            const creatures1::common::FixCatalogEntry& entry =
                creatures1::common::kFixCatalog[i];
            if (!seen[static_cast<std::size_t>(entry.row)]) {
                creatures1::common::set_compat_fixed(
                    entry.row,
                    creatures1::common::fix_tier_default_fixed(entry.tier));
                missing_any = true;
            }
        }
    }
    // A locked row has no player-facing switch, so a hand-edited file (or
    // one from before a row became locked) never keeps it off.
    for (std::size_t i = 0; i < creatures1::common::kFixCatalogSize; ++i) {
        const creatures1::common::FixCatalogEntry& entry =
            creatures1::common::kFixCatalog[i];
        if (entry.tier == creatures1::common::FixTier::locked &&
            !creatures1::common::compat_fixed(entry.row)) {
            creatures1::common::set_compat_fixed(entry.row, true);
            missing_any = true;
        }
    }
    if (missing_any) {
        write_fix_config(path);
    }
    creatures1::common::apply_native_rows_override();
#endif
}

bool C1StartupHost::main_window_exists() const {
    const CWinApp* application = AfxGetApp();
    return application != nullptr && application->m_pMainWnd != nullptr;
}

namespace {

// Not native: a test hook for the world equivalence test.  With
// C1_WORLD_ROUNDTRIP="<in>|<out>" the game makes its frame, view and an
// empty document, loads <in> with the document's Serialize, saves it at
// once to <out> with Serialize, and exits before any world tick.  This is
// what the test does with the original's SFCDoc::Serialize.  The process
// ends with ExitProcess so that closing the document does not save the
// world.
// The reason a round trip failed: on stderr, and in <out>.error beside the
// output file.
void report_round_trip_failure(const std::string& out_path, const char* reason) {
    std::fprintf(stderr, "C1_WORLD_ROUNDTRIP failed: %s\n", reason);
    std::fflush(stderr);
    if (std::FILE* file = std::fopen((out_path + ".error").c_str(), "w")) {
        std::fprintf(file, "%s\n", reason);
        std::fclose(file);
    }
}

void run_world_round_trip(CDocTemplate& document_template, const char* setting,
                          const std::function<void()>& start_sound) {
    const std::string paths(setting);
    const std::size_t bar = paths.find('|');
    if (bar == std::string::npos) {
        std::fprintf(stderr, "C1_WORLD_ROUNDTRIP must be <in>|<out>[|<ticks>]\n");
        ::ExitProcess(2);
    }
    const std::size_t second_bar = paths.find('|', bar + 1);
    const std::string out_text =
        paths.substr(bar + 1, second_bar == std::string::npos
                                  ? std::string::npos
                                  : second_bar - bar - 1);
    const long ticks = second_bar == std::string::npos
                           ? 0
                           : std::strtol(paths.c_str() + second_bar + 1, nullptr, 10);
    const CString in_path(paths.substr(0, bar).c_str());
    const CString out_path(out_text.c_str());
    CDocument* document = document_template.OpenDocumentFile(nullptr);
    if (document == nullptr) {
        ::ExitProcess(3);
    }
    auto* world = DYNAMIC_DOWNCAST(C1WindowsDocument, document);
    if (world == nullptr) {
        ::ExitProcess(3);
    }
    // As the game has: object scripts start and stop sounds in a tick.
    start_sound();
    // The new document seeded rand from the clock; the test's native side
    // starts from the C runtime's default seed, 1.
    // C1_HEADLESS_SEED gives a long unattended run another start.
    const char* seed = std::getenv("C1_HEADLESS_SEED");
    std::srand(seed == nullptr ? 1u : static_cast<unsigned>(std::strtoul(seed, nullptr, 10)));
    std::string error;
    if (!world->round_trip_world_for_test(in_path, out_path, ticks, error)) {
        report_round_trip_failure(out_text, error.c_str());
        ::ExitProcess(4);
    }
    ::ExitProcess(0);
}

} // namespace

bool C1StartupHost::prepare_embedded_main_window(std::string_view world_path) {
    if (document_template_ == nullptr) {
        return false;
    }
    if (const char* round_trip = std::getenv("C1_WORLD_ROUNDTRIP")) {
        run_world_round_trip(*document_template_, round_trip, [this]() {
            CWinApp* application = AfxGetApp();
            main_frame_ = application == nullptr
                              ? nullptr
                              : DYNAMIC_DOWNCAST(C1MainFrame,
                                                 application->m_pMainWnd);
            ensure_sound_system();
        });
    }

    // Ghidra's recovered virtual calls are CWinApp::OnFileNew for USER
    // privilege and CWinApp::OpenDocumentFile(World.sfc) otherwise.
    // Route both through the registered CSingleDocTemplate.  That keeps
    // document, view, frame, main-window, and OnNewDocument/serialization
    // behavior in MFC's actual template machinery instead of fabricating
    // a frame beside the document model.
    // Not native: refuse to run a world another copy of the game has open
    // (world_in_use.hpp).  USER mode loads the stored save path.
    const std::string world_file =
        app_state_.privilege_level ==
                    creatures1::application::PrivilegeLevel::user &&
                !world_save_path_.empty()
            ? world_save_path_
            : std::string(world_path);
    if (!claim_world(world_file)) {
        report_world_in_use(world_file);
        return false;
    }
    CDocument* document = nullptr;
    if (app_state_.privilege_level ==
        creatures1::application::PrivilegeLevel::user) {
        document = document_template_->OpenDocumentFile(nullptr);
    } else {
        const CString world_file(world_path.data(),
                                 static_cast<int>(world_path.size()));
        document = document_template_->OpenDocumentFile(world_file);
    }
    if (document == nullptr) {
        return false;
    }

    CWinApp* application = AfxGetApp();
    main_frame_ = application == nullptr
                      ? nullptr
                      : DYNAMIC_DOWNCAST(C1MainFrame,
                                         application->m_pMainWnd);
    // Not native: the SFC.OLE test hook (windows_sfc_ole_host.hpp), once
    // the world is open.  Exit code 0 when every step passed, 5 when not.
    if (const char* self_test = std::getenv("C1_SFC_OLE_SELFTEST");
        self_test != nullptr && main_frame_ != nullptr) {
        ::ExitProcess(creatures1::platform::run_sfc_ole_self_test(self_test) ? 0 : 5);
    }
    return main_frame_ != nullptr;
}

void C1StartupHost::accept_file_drops() {
    // LibreCreatures deviation: InitInstance (DragAcceptFiles at 0043f0aa)
    // lets the main window take dropped files, and MFC opens each one as a
    // world.  A file that is no world crashes the game, and a world replaces
    // the one being played and is saved over it on closing.
    if (LC_FIX(115)) {  // original-bugs.md row 115
        return;
    }
    if (main_frame_ != nullptr) {
        main_frame_->DragAcceptFiles(TRUE);
    }
}

void C1StartupHost::ensure_sound_system() {
    if (sound_manager_ != nullptr) {
        return;
    }
    const HWND owner_window = main_frame_ == nullptr
                                  ? nullptr
                                  : main_frame_->GetSafeHwnd();
    sound_host_ = std::make_unique<creatures1::platform::WindowsSoundSystemHost>(
        owner_window, primary_directories_.paths[1]);
    sound_manager_ = creatures1::sound::initialize_sound_system(*sound_host_);
    g_active_sound_manager = sound_manager_.get();
}

void C1StartupHost::start_pipe_server_if_needed() {
    if (main_frame_ == nullptr || pipe_server_ != nullptr) {
        return;
    }

    // InitializeDdeService @ 0x00401090 publishes the "Vivarium" service the
    // kits converse over; the native runs it from a CRT initialiser, which is
    // before there is a document for the conversation macros to own, so it
    // starts here with the rest of the external transports.
    if (auto* document = DYNAMIC_DOWNCAST(C1WindowsDocument,
                                          main_frame_->GetActiveDocument())) {
        start_dde_service(*document);
    }

    auto selected_creature_query = [this]() -> creatures1::objects::Object* {
        if (main_frame_ == nullptr) {
            return nullptr;
        }
        auto* document = DYNAMIC_DOWNCAST(
            C1WindowsDocument, main_frame_->GetActiveDocument());
        if (document == nullptr) {
            return nullptr;
        }
        auto* creature = document->selected_creature();
        if (creature == nullptr) {
            return nullptr;
        }
        try {
            return &document->object_for_creature(*creature);
        } catch (const std::out_of_range&) {
            return nullptr;
        }
    };

    // The macro chain is document-scoped, so the factory resolves the active
    // document per call rather than capturing one that may be closed.
    auto macro_holder_factory =
        [this](creatures1::scripting::MacroExecutionMode mode)
        -> std::unique_ptr<creatures1::scripting::MacroHolder> {
        if (main_frame_ == nullptr) {
            return nullptr;
        }
        auto* document = DYNAMIC_DOWNCAST(
            C1WindowsDocument, main_frame_->GetActiveDocument());
        if (document == nullptr) {
            return nullptr;
        }
        // One host per document.  Making a new host for every holder
        // destroyed the one each earlier holder still referred to, so a kit
        // that created several holders and then used an older one (the
        // Science Kit's Genetics page does) called into freed memory.
        if (macro_host_ == nullptr || macro_host_document_ != document) {
            if (macro_host_ != nullptr) {
                retired_macro_hosts_.push_back(std::move(macro_host_));
            }
            macro_host_ = std::make_unique<WindowsMacroHost>(*document);
            macro_host_document_ = document;
        }
        return std::make_unique<creatures1::scripting::MacroHolder>(
            mode, *macro_host_);
    };

    pipe_server_ = std::make_unique<
        creatures1::platform::WindowsPipeServerBoundary>(
        main_frame_->GetSafeHwnd(),
        std::move(macro_holder_factory),
        std::move(selected_creature_query),
        creatures1::platform::WindowsPipeServerBoundary::KitShutdown{});
    main_frame_->bind_pipe_server_boundary(pipe_server_.get());
    if (!pipe_server_->start()) {
        main_frame_->bind_pipe_server_boundary(nullptr);
        pipe_server_.reset();
    }
}

void C1StartupHost::show_startup_tip_dialog() {
    C1TipDialogPlatform platform(
        primary_directories_.paths[0], AfxGetMainWnd());
    // Startup honours "Show Tips on StartUp"; Help > Tip of the Day does not.
    creatures1::ui::show_tip_dialog_if_enabled_at_startup(platform);
}

void C1StartupHost::destroy_sound_manager_native() {
    if (g_active_sound_manager == sound_manager_.get()) {
        g_active_sound_manager = nullptr;
    }
    sound_manager_.reset();
    sound_host_.reset();
}

void C1StartupHost::terminate_launched_kit_processes_native() {
    if (main_frame_ != nullptr) {
        // The sweep is a MainFrameLifecyclePlatform operation; reach it
        // through that interface rather than widening the frame's own access.
        static_cast<creatures1::application::MainFrameLifecyclePlatform&>(
            *main_frame_)
            .terminate_launched_kit_processes();
    }
}

void C1StartupHost::stop_pipe_server_native() {
    stop_dde_service();
    if (pipe_server_ == nullptr) {
        return;
    }
    pipe_server_->stop();
    if (main_frame_ != nullptr) {
        main_frame_->bind_pipe_server_boundary(nullptr);
    }
    pipe_server_.reset();
}

C1ShutdownHost::C1ShutdownHost(C1StartupHost& startup_host, CWinApp& application)
    : startup_host_(startup_host), application_(application) {}


void report_startup_failure(const char* detail) {
    const std::string message =
        std::string("C1 startup failed: ") + (detail == nullptr ? "" : detail);
    ::OutputDebugStringA((message + "\n").c_str());
    {
        // Close the log before the modal box: a startup failure with no user
        // to dismiss the dialog must still leave the diagnostic on disk.
        std::ofstream log("Creatures.startup.log", std::ios::app);
        if (log.is_open()) {
            log << message << '\n';
        }
    }
    AfxMessageBox(message.c_str(), MB_OK | MB_ICONERROR, 0);
}

void C1ShutdownHost::terminate_launched_kit_processes() {
    startup_host_.terminate_launched_kit_processes_native();
}


void C1ShutdownHost::stop_pipe_server() {
    startup_host_.stop_pipe_server_native();
}

void C1ShutdownHost::destroy_sound_manager() {
    startup_host_.destroy_sound_manager_native();
}

void C1ShutdownHost::forward_default_exit_instance() {
    exit_code_ = application_.CWinApp::ExitInstance();
}


} // namespace creatures1::platform
