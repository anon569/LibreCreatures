#pragma once

// c1kitlib.dll: the data side shared by every C1 kit.  No UI, graphics or
// sound live here; those belong to the kit shell.
//
// The DLL boundary carries only abstract interfaces, factory functions and
// plain C types, so a kit and the DLL never share STL or MFC object layouts.
// Protocol values and reply parsing are header-only (c1kit/protocol.hpp).

#include <cstddef>
#include <cstdint>

#ifdef C1KITLIB_BUILD
#define C1KIT_API __declspec(dllexport)
#else
#define C1KIT_API __declspec(dllimport)
#endif

namespace c1kit {

// ---------------------------------------------------------------------------
// Kit -> game: the SFC.OLE macro conversation
// ---------------------------------------------------------------------------

// One primitive per SFC.OLE method.  Every call returns false when the
// automation call failed or the game answered FALSE.
class MacroTransport {
public:
    virtual ~MacroTransport() = default;

    // CreateMacro: request { VT_I2 mode } -> response { VT_I4 handle }.
    virtual bool create_macro(short mode, long& handle) = 0;
    // DestroyMacro: request { VT_I4 handle }.
    virtual bool destroy_macro(long handle) = 0;
    // LoadMacro: copies the script into the command buffer and sends it.
    virtual bool load_macro(long handle, const char* script) = 0;
    // ExecuteMacro: load + run (+ reply) in one call.
    virtual bool execute_macro(long handle, const char* script) = 0;
    // RequestMacro: runs the loaded script.  On success the reply (the
    // game's replacement BSTR) is readable through reply()/reply_length()
    // until the next call.
    virtual bool request_macro(long handle) = 0;
    virtual const char* reply() const = 0;
    // The reply up to its terminator (strlen).
    virtual std::size_t reply_length() const = 0;
    // The reply BSTR's whole byte length, for binary replies (`dde: lobe`)
    // that hold zero bytes.  It may run past the terminator.
    virtual std::size_t reply_bytes() const = 0;

    virtual void release() = 0;
};

enum class ConnectResult {
    connected,
    not_registered,   // CLSIDFromProgID("SFC.OLE") failed
    create_failed,    // CoCreateInstance failed; see hresult
    run_failed,       // OleRun failed; see hresult
    no_dispatch,      // the object has no IDispatch; see hresult
};

// Connects to the running game's SFC.OLE automation object in the same steps
// as MFC's COleDispatchDriver::CreateDispatch, which the 1996 kits used:
// CoCreateInstance for IUnknown with CLSCTX_ALL, OleRun, then IDispatch.
// (Under Wine this reaches OLEKitProxy's in-process forwarder.)  `buffer_bytes` is the
// size of the byte-length BSTR command buffer (Observation 0x400, Science
// Kit 0x1000).  Returns nullptr on failure.
C1KIT_API MacroTransport* connect_sfc_ole(std::size_t buffer_bytes,
                                          ConnectResult* result,
                                          long* hresult);

// Writes the text a kit shows when connect_sfc_ole fails: the system's
// message for `hresult` (the 1996 kits' CException::ReportError), else "Can
// not communicate with application", followed by the failing step and the
// code.  Always NUL-terminates a non-empty buffer.
C1KIT_API void describe_connect_failure(ConnectResult result, long hresult,
                                        char* buffer, std::size_t size);

// Under Wine, COM between two processes does not work (confirmed in the
// lab: CoGetClassObject/CoCreateInstance across processes fails with
// RPC_S_SERVER_UNAVAILABLE), so connect_sfc_ole cannot reach the game there.
// This is the same macro conversation -- the same text commands the game's
// PipeServer already parses -- sent straight to the game's own
// \\.\pipe\SFC_OLE, with no COM and no go-between.  `win32_error` is the
// Win32 code of the step that failed, for a message the caller builds
// itself (there is no HRESULT here to hand describe_connect_failure).
C1KIT_API MacroTransport* connect_sfc_ole_pipe(std::size_t buffer_bytes,
                                               ConnectResult* result,
                                               std::uint32_t* win32_error);

// ---------------------------------------------------------------------------
// Game -> kit: the kit's own OLE server and its Communicate method
// ---------------------------------------------------------------------------

// Implemented by the shell.  Called on the thread that pumps the kit's
// messages (the Wine proxy marshals onto the kit's main thread).
class KitEvents {
public:
    virtual ~KitEvents() = default;
    // Raw Communicate(header, payload); decode with c1kit::decode_communicate.
    // The return value is the kit's VT_BOOL answer.
    virtual bool on_communicate(std::int32_t header, std::int32_t payload) = 0;
    // The last external reference to the kit object went away.
    virtual void on_last_client_released() {}
};

struct KitIdentity {
    const char* prog_id = nullptr;         // e.g. "OVERVIEW.OLE"
    unsigned char clsid[16] = {};          // GUID bytes, little-endian fields
};

class KitServer {
public:
    virtual ~KitServer() = default;
    // CoRegisterClassObject(REGCLS_MULTIPLEUSE).  OLEKitProxy hooks this
    // call to find the kit, so it must happen in the kit's main thread.
    virtual bool register_class_object(long* hresult) = 0;
    virtual void revoke_class_object() = 0;
    virtual void release() = 0;
};

C1KIT_API KitServer* create_kit_server(const KitIdentity& identity,
                                       KitEvents& events);

// Under Wine, the game cannot reach a kit's class object over COM (the same
// limit as connect_sfc_ole_pipe above), so it starts a kit with a plain
// process launch instead and sends Communicate as two 32-bit words on
// \\.\pipe\Creatures1_Kit_Tool<tool_id> (WindowsPipeDispatchProxy on the
// game side).  This server opens that same pipe itself, in this process,
// and calls `events` directly -- there is no class object to register and
// nothing else involved.  `tool_id` is the kit's own copy of the slot
// number (LaunchArgs::tool_id from its command line).
C1KIT_API KitServer* create_kit_server_pipe(int tool_id, KitEvents& events);

// True when this process is running under Wine (checked once): ntdll
// exports wine_get_version there and nowhere on real Windows.  Chooses
// connect_sfc_ole vs connect_sfc_ole_pipe, and create_kit_server vs
// create_kit_server_pipe.
C1KIT_API bool running_under_wine();

// The major number of the Wine version this process runs under (9 for
// "9.0", 10 for "10.0-rc1"), or 0 on Windows or when ntdll's
// wine_get_version gives nothing that starts with a number.
C1KIT_API int wine_major_version();

// The leading whole number of a Wine version string, 0 when there is none.
inline int parse_wine_major_version(const char* version) {
    int major = 0;
    if (version == nullptr) {
        return 0;
    }
    for (; *version >= '0' && *version <= '9'; ++version) {
        if (major > 9999) {
            return 0;
        }
        major = major * 10 + (*version - '0');
    }
    return major;
}

// What COleObjectFactory::UpdateRegistryAll does for a kit run without
// /Embedding: HKCR\<ProgID>\CLSID, HKCR\CLSID\{clsid}\ProgID and
// HKCR\CLSID\{clsid}\LocalServer32 = "<exe_path>", quoted because the value
// is a command line.  Leaves any existing InprocServer32/InprocHandler32 keys
// alone.
C1KIT_API bool register_local_server(const KitIdentity& identity,
                                     const char* exe_path);

// Writes HKCU\Software\Gameware Development\Creatures 1\1.0\Tool<slot> as
// REG_SZ "<value_prog_id>|<name>|<help>|<slot>", as each 1996 kit does when
// run without /Embedding.
C1KIT_API bool write_tool_registration(int slot, const char* value_prog_id,
                                       const char* name, const char* help);

// ---------------------------------------------------------------------------
// Settings: the kits' CRegistryHandler
// ---------------------------------------------------------------------------

enum class SettingsScope {
    user,     // HKCU\SOFTWARE\<company>\<product>\<version>, read/write
    machine,  // HKLM\SOFTWARE\<company>\<product>\<version>, read-only
};

class KitSettings {
public:
    virtual ~KitSettings() = default;
    virtual bool is_open() const = 0;
    virtual bool read_dword(SettingsScope scope, const char* name,
                            std::uint32_t& value) const = 0;
    virtual bool read_binary(SettingsScope scope, const char* name,
                             void* buffer, std::size_t size) const = 0;
    // Reads a string into `buffer` (always NUL-terminated on success).
    virtual bool read_string(SettingsScope scope, const char* name,
                             char* buffer, std::size_t size) const = 0;
    virtual bool write_dword(const char* name, std::uint32_t value) = 0;
    virtual bool write_binary(const char* name, const void* data,
                              std::size_t size) = 0;
    virtual bool write_string(const char* name, const char* value) = 0;
    virtual void release() = 0;
};

enum class SettingsOpenPolicy {
    // The 1996 CRegistryHandler (Observation @ 0x00404460): the handler is
    // open only if the HKCU key is created AND the HKLM key opens.
    require_both_keys,
    // Open whenever the HKCU key can be created; HKLM reads just fail.
    user_key_only,
};

C1KIT_API KitSettings* open_kit_settings(const char* company,
                                         const char* product,
                                         const char* version,
                                         SettingsOpenPolicy policy);

// A directory the game records under SOFTWARE\Gameware Development\
// Creatures 1\1.0 ("Main Directory", "Palette Directory", ...).  The
// machine-wide key describes the installation; the per-user key follows the
// world being played (the launcher and the game switch it with the world).
// `prefer_world` reads the per-user key first; otherwise the machine key
// first.  Writes the path, NUL-terminated, and returns false when neither
// key has the value.
enum class GameDirectory {
    installation,  // art and data shipped with the game
    world,         // files that belong to the world being played
};
C1KIT_API bool read_game_directory(const char* value_name, GameDirectory which,
                                   char* buffer, std::size_t size);

} // namespace c1kit
