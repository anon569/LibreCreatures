#include "windows_extensions_dialog.hpp"

#include "windows_extension_config_host.hpp"
#include "../common/extensions.hpp"

#include <afxcmn.h>

#include <memory>
#include <string>
#include <vector>

namespace creatures1::platform {
namespace {

namespace common = creatures1::common;

constexpr UINT kControlList = 1001;
constexpr UINT kControlReset = 1002;
constexpr UINT kControlNote = 1003;
constexpr UINT kControlFirstSetting = 1100;

// Dialog units, as in the LibreFixes window (windows_fixes_dialog.cpp).
constexpr int kWidth = 340;
constexpr int kHeight = 240;
constexpr int kMargin = 7;
constexpr int kButtonWidth = 60;
constexpr int kButtonHeight = 14;
constexpr int kResetButtonWidth = 110;
constexpr int kNoteHeight = 18;
constexpr int kSettingLabelWidth = 150;
constexpr int kSettingChoiceWidth = 80;
constexpr int kSettingChoiceDropHeight = 80;

// State image 1 is the box empty, 2 is checked.
void set_row_checked(CListCtrl& list, int index, bool checked) {
    list.SetItemState(index, INDEXTOSTATEIMAGEMASK(checked ? 2 : 1),
                      LVIS_STATEIMAGEMASK);
}

bool row_checked(CListCtrl& list, int index) {
    return ((list.GetItemState(index, LVIS_STATEIMAGEMASK) >> 12) - 1) == 1;
}

CString wide(const std::string& text) {
    return CString(text.c_str());
}

// An empty frame; OnInitDialog makes the controls, so there is no .rc entry
// for this window.
std::vector<WORD> make_template() {
    std::vector<WORD> words;
    const auto push_dword = [&words](DWORD value) {
        words.push_back(LOWORD(value));
        words.push_back(HIWORD(value));
    };
    push_dword(DS_SETFONT | DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION |
               WS_SYSMENU | WS_THICKFRAME);
    push_dword(0);
    words.push_back(0);
    words.push_back(0);
    words.push_back(0);
    words.push_back(kWidth);
    words.push_back(kHeight);
    words.push_back(0);
    words.push_back(0);
    words.push_back(0);
    words.push_back(8);
    for (const wchar_t* face = L"MS Shell Dlg"; *face != L'\0'; ++face) {
        words.push_back(static_cast<WORD>(*face));
    }
    words.push_back(0);
    return words;
}

// One setting: its label, and a drop-down list of its values from the
// minimum up.
struct SettingControls {
    const common::ExtensionSettingEntry* entry = nullptr;
    std::unique_ptr<CStatic> label;
    std::unique_ptr<CComboBox> choice;
};

class ExtensionsDialog : public CDialog {
public:
    explicit ExtensionsDialog(CWnd* parent) : CDialog(), parent_(parent) {}

    INT_PTR run() {
        const std::vector<WORD> words = make_template();
        if (!InitModalIndirect(reinterpret_cast<LPCDLGTEMPLATE>(words.data()),
                               parent_)) {
            return -1;
        }
        return DoModal();
    }

protected:
    BOOL OnInitDialog() override {
        CDialog::OnInitDialog();
        SetWindowText(_T("LibreExtensions"));
        CFont* font = GetFont();

        CRect margin_rect(0, 0, kMargin, kButtonHeight);
        MapDialogRect(&margin_rect);
        margin_px_ = margin_rect.left;
        button_height_px_ = margin_rect.Height();
        CRect width_rect(0, 0, kButtonWidth, kNoteHeight);
        MapDialogRect(&width_rect);
        button_width_px_ = width_rect.Width();
        note_height_px_ = width_rect.Height();
        CRect setting_rect(0, 0, kSettingLabelWidth, kSettingChoiceDropHeight);
        MapDialogRect(&setting_rect);
        setting_label_width_px_ = setting_rect.Width();
        setting_drop_height_px_ = setting_rect.Height();
        CRect widths_rect(0, 0, kResetButtonWidth, 0);
        MapDialogRect(&widths_rect);
        reset_button_width_px_ = widths_rect.Width();
        CRect choice_rect(0, 0, kSettingChoiceWidth, 0);
        MapDialogRect(&choice_rect);
        setting_choice_width_px_ = choice_rect.Width();

        note_.Create(_T("LibreCreatures' own additions to the game. Off runs ")
                     _T("the game without them; saved worlds work either ")
                     _T("way. docs/extensions.md describes each."),
                     WS_CHILD | WS_VISIBLE | SS_LEFT, CRect(), this,
                     kControlNote);
        note_.SetFont(font);

        list_.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER |
                         LVS_REPORT | LVS_SINGLESEL | LVS_NOSORTHEADER,
                     CRect(), this, kControlList);
        list_.SetExtendedStyle(list_.GetExtendedStyle() |
                               LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
        list_.SetFont(font);
        list_.InsertColumn(0, _T("Extension"), LVCFMT_LEFT, kWidth);
        list_.SetRedraw(FALSE);
        int index = 0;
        for (const common::ExtensionCatalogEntry& entry :
             common::extension_catalog()) {
            const int item = list_.InsertItem(index++, wide(entry.label));
            list_.SetItemData(item, static_cast<DWORD_PTR>(entry.row));
            set_row_checked(list_, item, common::extension_enabled(entry.row));
        }
        list_.SetRedraw(TRUE);

        UINT id = kControlFirstSetting;
        for (const common::ExtensionSettingEntry& entry :
             common::extension_settings()) {
            SettingControls controls;
            controls.entry = &entry;
            controls.label = std::make_unique<CStatic>();
            controls.label->Create(
                wide(common::extension_setting_label(entry) + ":"),
                WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE, CRect(),
                this, id++);
            controls.label->SetFont(font);
            controls.choice = std::make_unique<CComboBox>();
            controls.choice->Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                        WS_VSCROLL | CBS_DROPDOWNLIST,
                                    CRect(), this, id++);
            controls.choice->SetFont(font);
            for (int value = entry.minimum; value <= entry.maximum; ++value) {
                controls.choice->AddString(
                    wide(common::extension_setting_value_name(entry, value)));
            }
            controls.choice->SetCurSel(common::extension_setting(entry.key) -
                                       entry.minimum);
            settings_.push_back(std::move(controls));
        }

        reset_.Create(_T("Reset to recommended"),
                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                      CRect(), this, kControlReset);
        reset_.SetFont(font);
        cancel_.Create(_T("Cancel"),
                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                       CRect(), this, IDCANCEL);
        cancel_.SetFont(font);
        ok_.Create(_T("OK"),
                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                   CRect(), this, IDOK);
        ok_.SetFont(font);

        CRect client;
        GetClientRect(&client);
        min_size_ = client.Size();
        layout(client.Width(), client.Height());
        return TRUE;
    }

    // The note on top, the list taking the room left, one line per setting
    // under it, and the buttons at the bottom.
    void layout(int width, int height) {
        if (!::IsWindow(note_.GetSafeHwnd())) {
            return;
        }
        const int line = button_height_px_ + margin_px_ / 2;
        const int buttons_top = height - margin_px_ - button_height_px_;
        const int settings_top =
            buttons_top - margin_px_ - static_cast<int>(settings_.size()) * line;
        note_.MoveWindow(margin_px_, margin_px_, width - margin_px_ * 2,
                         note_height_px_);
        const int list_top = margin_px_ + note_height_px_ + margin_px_ / 2;
        list_.MoveWindow(margin_px_, list_top, width - margin_px_ * 2,
                         settings_top - margin_px_ / 2 - list_top);
        CRect list_client;
        list_.GetClientRect(&list_client);
        list_.SetColumnWidth(0, list_client.Width());
        int top = settings_top;
        for (SettingControls& controls : settings_) {
            controls.label->MoveWindow(margin_px_, top, setting_label_width_px_,
                                       button_height_px_);
            // A drop-down list's height includes its open list.
            controls.choice->MoveWindow(
                margin_px_ + setting_label_width_px_ + margin_px_, top,
                setting_choice_width_px_, setting_drop_height_px_);
            top += line;
        }
        reset_.MoveWindow(margin_px_, buttons_top, reset_button_width_px_,
                          button_height_px_);
        cancel_.MoveWindow(
            width - margin_px_ - button_width_px_ * 2 - margin_px_, buttons_top,
            button_width_px_, button_height_px_);
        ok_.MoveWindow(width - margin_px_ - button_width_px_, buttons_top,
                       button_width_px_, button_height_px_);
    }

    afx_msg void OnSize(UINT type, int cx, int cy) {
        CDialog::OnSize(type, cx, cy);
        layout(cx, cy);
    }

    afx_msg void OnGetMinMaxInfo(MINMAXINFO* info) {
        if (min_size_.cx > 0 && min_size_.cy > 0) {
            info->ptMinTrackSize.x = min_size_.cx;
            info->ptMinTrackSize.y = min_size_.cy;
        }
    }

    // Changes only what the window shows; nothing is applied until OK.
    afx_msg void OnReset() {
        for (int index = 0; index < list_.GetItemCount(); ++index) {
            const int row = static_cast<int>(list_.GetItemData(index));
            const common::ExtensionCatalogEntry* entry =
                common::find_extension_catalog_entry(row);
            if (entry != nullptr) {
                set_row_checked(
                    list_, index,
                    entry->tier == common::ExtensionTier::default_on);
            }
        }
        for (SettingControls& controls : settings_) {
            controls.choice->SetCurSel(controls.entry->default_value -
                                       controls.entry->minimum);
        }
    }

    void OnOK() override {
        bool changed = false;
        for (int index = 0; index < list_.GetItemCount(); ++index) {
            const int row = static_cast<int>(list_.GetItemData(index));
            const bool checked = row_checked(list_, index);
            if (checked != common::extension_enabled(row)) {
                common::set_extension_enabled(row, checked);
                changed = true;
            }
        }
        for (SettingControls& controls : settings_) {
            const int selected = controls.choice->GetCurSel();
            if (selected == CB_ERR) {
                continue;
            }
            const int value = controls.entry->minimum + selected;
            if (value != common::extension_setting(controls.entry->key)) {
                common::set_extension_setting(controls.entry->key, value);
                changed = true;
            }
        }
        if (changed) {
            write_extension_config(extension_config_path());
        }
        CDialog::OnOK();
    }

    DECLARE_MESSAGE_MAP()

private:
    CWnd* parent_;
    CStatic note_;
    CListCtrl list_;
    std::vector<SettingControls> settings_;
    CButton reset_;
    CButton cancel_;
    CButton ok_;
    int margin_px_ = 0;
    int button_width_px_ = 0;
    int button_height_px_ = 0;
    int reset_button_width_px_ = 0;
    int note_height_px_ = 0;
    int setting_label_width_px_ = 0;
    int setting_choice_width_px_ = 0;
    int setting_drop_height_px_ = 0;
    CSize min_size_{0, 0};
};

BEGIN_MESSAGE_MAP(ExtensionsDialog, CDialog)
    ON_BN_CLICKED(kControlReset, &ExtensionsDialog::OnReset)
    ON_WM_SIZE()
    ON_WM_GETMINMAXINFO()
END_MESSAGE_MAP()

} // namespace

void show_extensions_dialog(CWnd* parent) {
    ExtensionsDialog dialog(parent);
    dialog.run();
}

} // namespace creatures1::platform
