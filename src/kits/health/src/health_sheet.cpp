// The Health Kit's sheet: the subject creature, the data files, the game
// conversations, polling and preferences.  The original's behaviour is in
// ../ORIGINAL.md.

#include "health.hpp"
#include "health_ids.hpp"

#include <fstream>
#include <iterator>

namespace health {
namespace {

constexpr char kCompany[] = "Gameware Development";
constexpr char kProduct[] = "Creatures 1\\Health Kit";
constexpr char kVersion[] = "1.0";

struct WindowLocation {
    std::int32_t left;
    std::int32_t top;
};
struct WindowSize {
    std::int32_t width;
    std::int32_t height;
};

bool read_file(const std::string& path, std::vector<std::uint8_t>& bytes) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

bool write_file(const std::string& path, const std::vector<std::uint8_t>& bytes) {
    const std::string temporary = path + ".new";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) {
            return false;
        }
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        if (!out) {
            return false;
        }
    }
    return MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
}

std::string first_field(const std::string& reply) {
    std::string field = reply.substr(0, reply.find('|'));
    while (!field.empty() && (field.back() == ' ' || field.back() == '\0')) {
        field.pop_back();
    }
    return field;
}

} // namespace

HealthPage::HealthPage(HealthSheet& sheet, UINT title_string)
    : LayoutPage(sheet, kDialogPage, title_string), sheet_(sheet) {}

BEGIN_MESSAGE_MAP(HealthSheet, c1kitshell::KitSheet)
    ON_WM_CREATE()
    ON_WM_TIMER()
    ON_WM_SIZE()
    ON_WM_CLOSE()
    ON_WM_DESTROY()
    ON_WM_INITMENUPOPUP()
END_MESSAGE_MAP()

void HealthSheet::add_kit_options(CMenu& options) {
    options.AppendMenu(MF_STRING, kOptionRefillDispensary, _T("Refill &Dispensary"));
}

void HealthSheet::OnInitMenuPopup(CMenu* menu, UINT index, BOOL system_menu) {
    c1kitshell::KitSheet::OnInitMenuPopup(menu, index, system_menu);
    enable_kit_option(kOptionRefillDispensary, c1kit::shop_needs_refill(shop_));
}

// Every item back to the shipped stock, written at once like any change to
// the stock, and shown on whichever look's shop page is up.
bool HealthSheet::on_kit_option(UINT id) {
    if (id != kOptionRefillDispensary) return false;
    if (c1kit::shop_needs_refill(shop_)) {
        c1kit::refill_shop(shop_);
        save_shop();
        doctor_page_.refresh();
        if (classic_doctor_) classic_doctor_->refresh();
    }
    return true;
}

// The original opened on a cover page and played sound; neither is in this
// build, except in the classic look (the original beside this one, with the
// pictures its pages use from the game's folder): then the pages are the
// 1996 ones, after the cover.  The pages are in the original's order.
HealthSheet::HealthSheet(CFont& default_font)
    : KitSheet(kStringToolName, kStringPausedMarker),
      default_font_(default_font),
      fitness_page_(*this),
      drives_page_(*this),
      brain_page_(*this),
      doctor_page_(*this, *this, kDialogPage, kStringDoctorTab) {
    m_psh.dwFlags |= PSH_USEHICON;
    m_psh.hIcon = AfxGetApp()->LoadIcon(kIconKit);
    classic_ = c1kitshell::ClassicArt::find({}, {_T("PREVU"), _T("NEXTU"), _T("EARTHU")}, {kIconKit});
    for (const char* picture : {kCoverPicture, "Skeleton.bmp", "Lobes.bmp", kDoctorBoard}) {
        if (classic_ && ::GetFileAttributesA(game_file(picture).c_str()) == INVALID_FILE_ATTRIBUTES) {
            classic_.reset();
        }
    }
    if (classic_) {
        cover_ = std::make_unique<c1kitshell::CoverPage>(kDialogCover, kCoverPicture, kIconKit);
        classic_fitness_ = std::make_unique<ClassicFitnessPage>(*this);
        classic_drives_ = std::make_unique<ClassicDrivesPage>(*this);
        classic_brain_ = std::make_unique<ClassicBrainPage>(*this);
        c1kitshell::ShopHost& shop = *this;  // a private base: converted here
        classic_doctor_ = std::make_unique<c1kitshell::ClassicShopPage>(
            *this, shop, *classic_, kDialogClassicDoctor, kStringDoctorTab, kDoctorBoard, false);
        AddPage(cover_.get());
        AddPage(classic_fitness_.get());
        AddPage(classic_drives_.get());
        AddPage(classic_brain_.get());
        AddPage(classic_doctor_.get());
        return;
    }
    AddPage(&fitness_page_);
    AddPage(&drives_page_);
    AddPage(&brain_page_);
    AddPage(&doctor_page_);
}

HealthSheet::~HealthSheet() {
    if (registry_ != nullptr) {
        registry_->release();
    }
}

bool HealthSheet::create_window() {
    load_data_files();
    const DWORD sizing = classic_ ? 0 : WS_MAXIMIZEBOX | WS_THICKFRAME;  // classic: fixed
    return Create(nullptr,
                  WS_POPUP | WS_VISIBLE | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | sizing,
                  WS_EX_DLGMODALFRAME) != FALSE;
}

int HealthSheet::OnCreate(LPCREATESTRUCT create) {
    EnableStackedTabs(FALSE);
    if (c1kitshell::KitSheet::OnCreate(create) == -1) {
        return -1;
    }
    SendMessage(WM_SETFONT, reinterpret_cast<WPARAM>(default_font_.GetSafeHandle()), 0);
    registry_ = c1kit::open_kit_settings(kCompany, kProduct, kVersion,
                                         c1kit::SettingsOpenPolicy::user_key_only);
    if (registry_ == nullptr || !registry_->is_open()) {
        return -1;
    }
    return 0;
}

BOOL HealthSheet::OnInitDialog() {
    const BOOL result = c1kitshell::KitSheet::OnInitDialog();
    if (!classic_) {
        enable_resizing(CSize(kDefaultPageWidthDlu, kDefaultPageHeightDlu),
                        BrainPage::smallest_size(fitness_page_));
    }
    install_options(registry_, classic());
    enable_ambience(kAmbience, kAmbienceVolume);
    load_preferences();
    return result;
}

std::string HealthSheet::game_file(const std::string& name) const {
    const CString directory = c1kitshell::game_directory_setting("Main Directory");
    return std::string(CStringA(directory)) + name;
}

// allchemicals.str (the drive names), the palette, and the shop.
void HealthSheet::load_data_files() {
    std::vector<std::uint8_t> bytes;
    if (!read_file(game_file(c1kit::kAllChemicalsFileName), bytes) ||
        !c1kit::parse_chemical_names(bytes, chemical_names_)) {
        chemical_names_.assign(c1kit::kChemicalCount, std::string());
    }
    const CString palettes = c1kitshell::game_directory_setting("Palette Directory");
    palette_.load(std::string(CStringA(palettes.IsEmpty() ? CString(_T("Palettes\\")) : palettes)) +
                  "palette.dta");
    shop_.clear();
    if (read_file(game_file(c1kit::kHealthShopFileName), bytes) &&
        !c1kit::parse_shop(bytes, shop_)) {
        shop_.clear();
    }
}

// Fix (bug 1): the shop is written as soon as an item is used; the
// original wrote it only when the page released its items as the kit shut
// down, which does not happen when the game terminates the kit on
// "app: quit".
bool HealthSheet::run_shop_command(const std::string& script) {
    std::string reply;
    return query(script, reply);
}

bool HealthSheet::save_shop() {
    const std::string path = game_file(c1kit::kHealthShopFileName);
    if (!write_file(path, c1kit::serialize_shop(shop_))) {
        AfxMessageBox(CString(_T("The Health Kit could not write ")) + CString(path.c_str()) + _T("."));
        return false;
    }
    return true;
}

void HealthSheet::load_preferences() {
    WindowSize size = {};
    if (!classic_ &&
        registry_->read_binary(c1kit::SettingsScope::user, "Size", &size, sizeof(size)) &&
        size.width > 0 && size.height > 0) {
        set_window_size(CSize(size.width, size.height));
    }
    CRect window;
    GetWindowRect(&window);
    const int max_left = GetSystemMetrics(SM_CXSCREEN) - window.Width();
    const int max_top = GetSystemMetrics(SM_CYSCREEN) - window.Height();
    WindowLocation location = {0x100, 0x80};
    if (!registry_->read_binary(c1kit::SettingsScope::user, "Location", &location,
                                sizeof(location))) {
        location = {0x100, 0x80};
    }
    // "Page" counts the original's cover as page 0 (the key is shared).
    std::uint32_t page = 1;
    registry_->read_dword(c1kit::SettingsScope::user, "Page", page);
    saved_page_ = classic_ ? static_cast<int>(page) : page > 0 ? static_cast<int>(page) - 1 : 0;
    const int left = location.left < max_left ? location.left : max_left;
    const int top = location.top < max_top ? location.top : max_top;
    SetWindowPos(always_on_top() ? &wndTopMost : &wndNoTopMost, left < 0 ? 0 : left,
                 top < 0 ? 0 : top, 0, 0, SWP_NOSIZE | SWP_SHOWWINDOW);
    SetTimer(kTimerStartup, kStartupDelayMs, nullptr);
}

void HealthSheet::save_preferences() {
    if (registry_ == nullptr || GetSafeHwnd() == nullptr) {
        return;
    }
    WINDOWPLACEMENT placement = {sizeof(placement)};
    GetWindowPlacement(&placement);
    const CRect window(placement.rcNormalPosition);
    const WindowLocation location = {window.left < 0 ? 0 : window.left,
                                     window.top < 0 ? 0 : window.top};
    const WindowSize size = {window.Width(), window.Height()};
    registry_->write_binary("Location", &location, sizeof(location));
    if (!classic_) {
        registry_->write_binary("Size", &size, sizeof(size));  // the classic window is fixed
    }
    registry_->write_dword("Page", static_cast<std::uint32_t>(GetActiveIndex() + (classic_ ? 0 : 1)));
}

// One query holder, and one brain report holder, for the kit's lifetime (the
// original kept one per page).
bool HealthSheet::query(const std::string& script, std::string& reply) {
    reply.clear();
    return conversation_ && !quitting() &&
           conversation_->query_reusing_holder(c1kit::kMacroModeQuery, script.c_str(), reply);
}

bool HealthSheet::brain_report(int mode, std::string& reply) {
    reply.clear();
    return report_conversation_ && !quitting() &&
           report_conversation_->query_reusing_holder(
               c1kit::kMacroModeBrainReport, c1kit::brain_report_script(mode, 0).c_str(), reply);
}

void HealthSheet::connect() {
    if (!connect_to_game(kCommandBufferBytes)) {
        return;
    }
    connected_ = true;
    if (c1kit::MacroTransport* game = transport()) {
        conversation_ = std::make_unique<c1kit::MacroConversation>(*game);
        report_conversation_ = std::make_unique<c1kit::MacroConversation>(*game);
    }
    take_subject();
    if (saved_page_ > 0 && saved_page_ < GetPageCount()) {
        SetActivePage(saved_page_);
        layout_pages();
    }
    SetTimer(kTimerPoll, kPollMs, nullptr);
}

// `putv ownr`: the creature selected in the game.  Fix (bug 2): with none
// selected the pages say so; the original looped on a modal "There is no
// subject" box.
void HealthSheet::take_subject() {
    subject_ = Subject();
    lobes_.clear();
    std::string reply;
    int owner = 0;
    if (query("dde: putv ownr,endm", reply) && c1kit::parse_first_value(reply, owner) &&
        owner != 0) {
        subject_.present = true;
        if (query(c1kit::kMonikerQuery, reply)) {
            subject_.moniker = first_field(reply);
        }
        if (query("dde: getb cnam,endm", reply)) {
            subject_.name = first_field(reply);
        }
        c1kit::MacroConversation* conversation = conversation_.get();
        if (conversation != nullptr &&
            conversation->query_binary(c1kit::kMacroModeQuery, c1kit::kLobeQuery, reply)) {
            c1kit::parse_lobe_reply(reply, lobes_);
        }
    }
    update_title();
    fitness_page_.subject_changed();
    drives_page_.subject_changed();
    brain_page_.subject_changed();
    if (auto* page = dynamic_cast<HealthPage*>(GetActivePage())) {
        page->poll();
    }
}

void HealthSheet::update_title() {
    const CString name = subject_.present ? CString(subject_.name.c_str())
                                          : CString(_T("no creature selected"));
    if (paused()) {
        SetWindowText(c1kitshell::load_string(kStringTitlePaused) +
                      c1kitshell::load_string(kStringPausedMarker) + name);
    } else {
        SetWindowText(c1kitshell::load_string(kStringTitle) + name);
    }
}

void HealthSheet::OnTimer(UINT_PTR timer_id) {
    if (timer_id == kTimerStartup) {
        KillTimer(kTimerStartup);
        connect();
    } else if (timer_id == kTimerPoll && !paused() && subject_.present && !quitting()) {
        if (auto* page = dynamic_cast<HealthPage*>(GetActivePage())) {
            page->poll();
        }
    }
    c1kitshell::KitSheet::OnTimer(timer_id);
}

// Control states: 6 the selection changed, 7 its name changed, 8 close,
// 9 the game paused or resumed.
void HealthSheet::on_control_state(std::uint8_t state) {
    switch (state) {
    case 6:
        if (!paused()) {
            take_subject();
        }
        return;
    case 7:
        if (!paused() && subject_.present) {
            std::string reply;
            if (query("dde: getb cnam,endm", reply)) {
                subject_.name = first_field(reply);
            }
            update_title();
        }
        return;
    case c1kit::kControlStateClose:
        PostMessage(WM_CLOSE);
        return;
    case c1kit::kControlStatePause:
        game_paused_ = !game_paused_;
        update_title();
        if (!paused() && connected_) {
            take_subject();
        }
        return;
    default:
        return;
    }
}

void HealthSheet::OnSize(UINT type, int cx, int cy) {
    c1kitshell::KitSheet::OnSize(type, cx, cy);
    const bool minimised = type == SIZE_MINIMIZED;
    if (minimised != minimised_) {
        minimised_ = minimised;
        update_title();
        if (!paused() && connected_) {
            take_subject();
        }
    }
}

void HealthSheet::before_skin_change() {
    save_preferences();
}

void HealthSheet::before_game_quit() {
    save_preferences();
}

void HealthSheet::OnClose() {
    request_game_quit();
}

void HealthSheet::OnDestroy() {
    KillTimer(kTimerPoll);
    if (!quitting()) {
        if (conversation_) conversation_->close();
        if (report_conversation_) report_conversation_->close();
    }
    save_preferences();
    c1kitshell::KitSheet::OnDestroy();
}

} // namespace health

// ===========================================================================
// Kit definition
// ===========================================================================

namespace {

c1kitshell::KitSheet* create_health_window(CFont& font) {
    auto* sheet = new health::HealthSheet(font);
    if (!sheet->create_window()) {
        delete sheet;
        return nullptr;
    }
    return sheet;
}

c1kitshell::KitDefinition make_definition() {
    c1kitshell::KitDefinition kit;
    kit.identity.prog_id = "Health.OLE";
    // {7CCFFEC1-A43D-11CF-BBF2-0020AF71E433}
    const GUID clsid = {0x7ccffec1, 0xa43d, 0x11cf,
                        {0xbb, 0xf2, 0x00, 0x20, 0xaf, 0x71, 0xe4, 0x33}};
    memcpy(kit.identity.clsid, &clsid, sizeof(clsid));
    kit.tool_slot = 3;
    kit.original_file_name = "Health Kit";
    kit.tool_value_prog_id = "Health.OLE";
    kit.tool_name_string = health::kStringToolName;
    kit.tool_help_string = health::kStringToolHelp;
    kit.ole_init_failed_string = health::kStringOleInitFailed;
    kit.create_main_window = &create_health_window;
    return kit;
}

} // namespace

const c1kitshell::KitDefinition& c1kitshell::kit_definition() {
    static const KitDefinition kit = make_definition();
    return kit;
}
