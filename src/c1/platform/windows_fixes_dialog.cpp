#include "windows_fixes_dialog.hpp"

#if defined(LC_COMPAT_RUNTIME)

#include "windows_shell.hpp"
#include "../common/compat.hpp"
#include "../common/fix_catalog.hpp"
#include "../common/lab_trace.hpp"

#include <afxcmn.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <map>
#include <vector>

namespace creatures1::platform {
namespace {

constexpr UINT kControlList = 1001;
constexpr UINT kControlReset = 1002;
constexpr UINT kControlNote = 1003;
constexpr UINT kControlChoiceCaption = 1004;
// kControlChoiceFirst + i is the i-th choice's radio button.
constexpr UINT kControlChoiceFirst = 1010;
constexpr std::size_t kMaxChoices = 4;

constexpr int kWidth = 400;
constexpr int kHeight = 290;
constexpr int kMargin = 7;
constexpr int kButtonWidth = 60;
constexpr int kButtonHeight = 14;
constexpr int kResetButtonWidth = 110;
constexpr int kChoiceLineHeight = 11;
constexpr int kChoiceIndent = 8;
constexpr int kChoiceGap = 4;

// Checked/unchecked through CListCtrl's own item-state API (no listview
// macro header needed beyond afxcmn.h, which the whole project already
// includes): state image 1 is the box empty, 2 is checked.
void set_row_checked(CListCtrl& list, int index, bool checked) {
    list.SetItemState(index, INDEXTOSTATEIMAGEMASK(checked ? 2 : 1),
                      LVIS_STATEIMAGEMASK);
}

bool row_checked(CListCtrl& list, int index) {
    return ((list.GetItemState(index, LVIS_STATEIMAGEMASK) >> 12) - 1) == 1;
}

// "Category: label", "(always on)" after a locked row and, while a row with
// choices is checked, the name of the choice it runs.
CString row_text(const creatures1::common::FixCatalogEntry& entry,
                 bool checked, int choice) {
    CString text;
    text.Format(_T("%hs: %hs"), entry.category, entry.label);
    if (entry.tier == creatures1::common::FixTier::locked) {
        text += _T(" (always on)");
    } else if (checked) {
        if (const creatures1::common::FixChoice* found =
                creatures1::common::find_fix_choice(entry, choice)) {
            CString name;
            name.Format(_T(" (%hs)"), found->name);
            text += name;
        }
    }
    return text;
}

// One radio button's text: "Name (recommended): description".
CString choice_text(const creatures1::common::FixChoice& choice) {
    CString text;
    text.Format(_T("%hs%s: %hs"), choice.name,
                choice.value == 1 ? _T(" (recommended)") : _T(""),
                choice.description);
    return text;
}

// An empty frame; OnInitDialog makes the controls, as windows_error_dialog
// does, so there is no .rc entry (and so no per-language dialog work) for
// this window.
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

class FixesDialog : public CDialog {
public:
    explicit FixesDialog(CWnd* parent) : CDialog(), parent_(parent) {}

    INT_PTR run() {
        // Not native: InitModalIndirect actually creates the HWND;
        // lab_trace's own timestamp column (already on every line, the same
        // clock everywhere) lets this be compared against OnLibreFixes'
        // "command handler entered" line (before this) and OnInitDialog's
        // "begin"/"end" lines (during DoModal, below) to see where time
        // goes when opening is slow even with no slow world tick nearby.
        const auto start = std::chrono::steady_clock::now();
        const std::vector<WORD> words = make_template();
        if (!InitModalIndirect(reinterpret_cast<LPCDLGTEMPLATE>(words.data()),
                               parent_)) {
            return -1;
        }
        const double init_ms = std::chrono::duration<double, std::milli>(
                                   std::chrono::steady_clock::now() - start)
                                   .count();
        creatures1::common::lab_trace(
            creatures1::common::LabTrace::timing,
            "LibreFixes: InitModalIndirect took %.1fms", init_ms);
        return DoModal();
    }

protected:
    BOOL OnInitDialog() override {
        creatures1::common::lab_trace(creatures1::common::LabTrace::timing,
                                      "LibreFixes: OnInitDialog begin");
        const auto start = std::chrono::steady_clock::now();
        CDialog::OnInitDialog();
        SetWindowText(_T("LibreFixes"));
        CFont* font = GetFont();

        // Pixel margins, converted once from the template's dialog units;
        // layout() below repeats with these for every size the window is
        // resized to, dialog units only make sense against the original
        // template rect.
        CRect margin_rect(0, 0, kMargin, kButtonHeight);
        MapDialogRect(&margin_rect);
        margin_px_ = margin_rect.Width();
        button_height_px_ = margin_rect.Height();
        CRect width_rect(0, 0, kButtonWidth, 18);
        MapDialogRect(&width_rect);
        button_width_px_ = width_rect.Width();
        note_height_px_ = width_rect.Height();
        CRect reset_width_rect(0, 0, kResetButtonWidth, 0);
        MapDialogRect(&reset_width_rect);
        reset_button_width_px_ = reset_width_rect.Width();

        note_.Create(_T("Fixes for defects in the original game. Off runs ")
                     _T("the original behaviour. docs/original-bugs.md has ")
                     _T("the story on each."),
                     WS_CHILD | WS_VISIBLE | SS_LEFT, CRect(), this,
                     kControlNote);
        note_.SetFont(font);

        list_.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER |
                         LVS_REPORT | LVS_SINGLESEL | LVS_NOSORTHEADER,
                     CRect(), this, kControlList);
        list_.SetExtendedStyle(list_.GetExtendedStyle() |
                               LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
        list_.SetFont(font);
        list_.InsertColumn(0, _T("Fix"), LVCFMT_LEFT, kWidth);

        // Not native: WM_SETREDRAW off for the whole insert -- otherwise a
        // visible, LVS_EX_CHECKBOXES-styled CListCtrl relays out and
        // repaints on every single InsertItem, turning 62 rows into tens of
        // milliseconds (measured: ~80ms) every time this dialog opens.
        list_.SetRedraw(FALSE);
        populating_ = true;
        for (std::size_t i = 0; i < creatures1::common::kFixCatalogSize; ++i) {
            const creatures1::common::FixCatalogEntry& entry =
                creatures1::common::kFixCatalog[i];
            const bool fixed = creatures1::common::compat_fixed(entry.row);
            if (entry.choice_count > 0) {
                choices_[entry.row] =
                    creatures1::common::compat_choice(entry.row);
                max_choices_ = (std::max)(max_choices_, entry.choice_count);
            }
            const int index = list_.InsertItem(
                static_cast<int>(i),
                row_text(entry, fixed, pending_choice(entry.row)));
            list_.SetItemData(index, static_cast<DWORD_PTR>(entry.row));
            set_row_checked(list_, index, fixed);
        }
        populating_ = false;
        list_.SetRedraw(TRUE);
        if (max_choices_ > kMaxChoices) {
            max_choices_ = kMaxChoices;
        }

        // Under the list: the selected row's choices, if it has any.  The
        // space is kept whichever row is selected, so the list does not
        // jump under the mouse.  The buttons are one radio group (WS_GROUP
        // on the first, and on Reset after the last), so the arrow keys move
        // the choice; refresh_choices makes the checked one the tab stop.
        choice_caption_.Create(_T(""), WS_CHILD | SS_LEFT | SS_ENDELLIPSIS,
                               CRect(), this, kControlChoiceCaption);
        choice_caption_.SetFont(font);
        for (std::size_t i = 0; i < max_choices_; ++i) {
            choice_buttons_[i].Create(
                _T(""), WS_CHILD | BS_AUTORADIOBUTTON | (i == 0 ? WS_GROUP : 0),
                CRect(), this, kControlChoiceFirst + static_cast<UINT>(i));
            choice_buttons_[i].SetFont(font);
        }
        CRect choice_rect(0, 0, kChoiceIndent, kChoiceLineHeight);
        MapDialogRect(&choice_rect);
        choice_indent_px_ = choice_rect.Width();
        choice_line_px_ = choice_rect.Height();
        CRect gap_rect(0, 0, 0, kChoiceGap);
        MapDialogRect(&gap_rect);
        choice_gap_px_ = gap_rect.Height();

        reset_.Create(_T("Reset to recommended"),
                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_GROUP |
                          BS_PUSHBUTTON,
                      CRect(), this, kControlReset);
        reset_.SetFont(font);

        cancel_.Create(_T("Cancel"), WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                         BS_PUSHBUTTON,
                       CRect(), this, IDCANCEL);
        cancel_.SetFont(font);

        ok_.Create(_T("OK"), WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                 BS_DEFPUSHBUTTON,
                   CRect(), this, IDOK);
        ok_.SetFont(font);

        widen_for_choices(font);

        // The whole window's size, frame and title included: that is what
        // WM_GETMINMAXINFO limits.
        CRect window;
        GetWindowRect(&window);
        min_size_ = window.Size();
        CRect client;
        GetClientRect(&client);
        layout(client.Width(), client.Height());
        const double body_ms = std::chrono::duration<double, std::milli>(
                                   std::chrono::steady_clock::now() - start)
                                   .count();
        creatures1::common::lab_trace(
            creatures1::common::LabTrace::timing,
            "LibreFixes: OnInitDialog end (body took %.1fms)", body_ms);
        return TRUE;
    }

    // Repositions every control for a client area of `width` by `height`
    // pixels: called once from OnInitDialog (the template's own size) and
    // again on every WM_SIZE, so the window can be resized (the list is the
    // one control worth more room; the note and buttons just follow the
    // edges they're pinned to).
    void layout(int width, int height) {
        if (!::IsWindow(note_.GetSafeHwnd())) {
            return;
        }
        const int inner_width = width - margin_px_ * 2;
        const int buttons_top = height - margin_px_ - button_height_px_;
        place(note_, margin_px_, margin_px_, inner_width, note_height_px_);
        const int list_top = margin_px_ + note_height_px_ + margin_px_ / 2;
        // The caption line and one line per choice, when any row has them.
        const int choices_height =
            max_choices_ == 0
                ? 0
                : choice_line_px_ * static_cast<int>(max_choices_ + 1) +
                      choice_gap_px_ * 2;
        const int list_bottom = buttons_top - margin_px_ - choices_height;
        place(list_, margin_px_, list_top, inner_width, list_bottom - list_top);
        if (max_choices_ > 0) {
            int top = list_bottom + choice_gap_px_;
            place(choice_caption_, margin_px_, top, inner_width,
                  choice_line_px_);
            for (std::size_t i = 0; i < max_choices_; ++i) {
                top += choice_line_px_;
                place(choice_buttons_[i], margin_px_ + choice_indent_px_, top,
                      inner_width - choice_indent_px_, choice_line_px_);
            }
        }
        CRect list_client;
        list_.GetClientRect(&list_client);
        list_.SetColumnWidth(0, list_client.Width());
        place(reset_, margin_px_, buttons_top, reset_button_width_px_,
              button_height_px_);
        place(cancel_, width - margin_px_ * 2 - button_width_px_ * 2,
              buttons_top, button_width_px_, button_height_px_);
        place(ok_, width - margin_px_ - button_width_px_, buttons_top,
              button_width_px_, button_height_px_);
    }

    // Moves a control only if its place or size changes, and has it drawn
    // afresh rather than moved with its picture: the controls move one after
    // another, so the grown list can already lie over the old place of a
    // button, whose picture would come along damaged.  Under Wine a list
    // scrolled to its end that grew also kept old rows in its picture.
    void place(CWnd& control, int x, int y, int width, int height) {
        const CRect wanted(CPoint(x, y), CSize(width, height));
        if (placed_rect(control) != wanted) {
            control.SetWindowPos(nullptr, x, y, width, height,
                                 SWP_NOZORDER | SWP_NOACTIVATE |
                                     SWP_NOCOPYBITS);
        }
    }

    CRect placed_rect(CWnd& control) {
        CRect rect;
        control.GetWindowRect(&rect);
        ScreenToClient(&rect);
        return rect;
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

    // Changes only the checkboxes shown; nothing is applied or written
    // until OK, so this is safe to try and back out of with Cancel.  A
    // locked row is already checked and stays checked.
    afx_msg void OnReset() {
        for (int index = 0; index < list_.GetItemCount(); ++index) {
            const int row = static_cast<int>(list_.GetItemData(index));
            const creatures1::common::FixCatalogEntry* entry =
                creatures1::common::find_fix_catalog_entry(row);
            if (entry != nullptr) {
                if (entry->choice_count > 0) {
                    choices_[row] = 1;
                }
                set_row_checked(
                    list_, index,
                    creatures1::common::fix_tier_default_fixed(entry->tier));
                refresh_row(index);
            }
        }
        refresh_choices();
    }

    // A checkbox ticked or cleared, or another row selected: the row's own
    // text and the choices under the list follow.
    afx_msg void OnListItemChanged(NMHDR* header, LRESULT* result) {
        *result = 0;
        const auto* view = reinterpret_cast<NMLISTVIEW*>(header);
        if (populating_ || (view->uChanged & LVIF_STATE) == 0 ||
            view->iItem < 0) {
            return;
        }
        if (((view->uNewState ^ view->uOldState) & LVIS_STATEIMAGEMASK) != 0) {
            refresh_row(view->iItem);
        }
        refresh_choices();
    }

    afx_msg void OnChoiceClicked(UINT id) {
        const int index = selected_index();
        if (index < 0) {
            return;
        }
        const int row = static_cast<int>(list_.GetItemData(index));
        const creatures1::common::FixCatalogEntry* entry =
            creatures1::common::find_fix_catalog_entry(row);
        const std::size_t choice = id - kControlChoiceFirst;
        if (entry == nullptr || choice >= entry->choice_count) {
            return;
        }
        choices_[row] = entry->choices[choice].value;
        refresh_row(index);
        refresh_choices();
    }

    // A locked row's checkbox cannot be unchecked: veto any state-image
    // change the list control is about to make to it.  The row is still a
    // normal list item otherwise (selectable, readable), so this is the one
    // targeted way to stop just the checkbox without disabling the control.
    afx_msg void OnListItemChanging(NMHDR* header, LRESULT* result) {
        *result = FALSE;
        const auto* view = reinterpret_cast<NMLISTVIEW*>(header);
        // Only a transition away from checked is ever vetoed: the
        // population loop's own first SetItemState checks a locked row
        // (old state has no image yet) and must go through, same as
        // Reset's.  Only a later attempt -- a click -- to uncheck it is
        // blocked.
        if ((view->uChanged & LVIF_STATE) == 0 ||
            (view->uNewState & LVIS_STATEIMAGEMASK) ==
                INDEXTOSTATEIMAGEMASK(2)) {
            return;
        }
        const int row = static_cast<int>(list_.GetItemData(view->iItem));
        const creatures1::common::FixCatalogEntry* entry =
            creatures1::common::find_fix_catalog_entry(row);
        *result = entry != nullptr &&
                 entry->tier == creatures1::common::FixTier::locked;
    }

    // Greys a locked row's text so "always on" reads as disabled, not just
    // a label.
    afx_msg void OnListCustomDraw(NMHDR* header, LRESULT* result) {
        auto* draw = reinterpret_cast<NMLVCUSTOMDRAW*>(header);
        switch (draw->nmcd.dwDrawStage) {
        case CDDS_PREPAINT:
            *result = CDRF_NOTIFYITEMDRAW;
            return;
        case CDDS_ITEMPREPAINT: {
            const int row = static_cast<int>(
                list_.GetItemData(static_cast<int>(draw->nmcd.dwItemSpec)));
            const creatures1::common::FixCatalogEntry* entry =
                creatures1::common::find_fix_catalog_entry(row);
            if (entry != nullptr &&
                entry->tier == creatures1::common::FixTier::locked) {
                draw->clrText = ::GetSysColor(COLOR_GRAYTEXT);
            }
            *result = CDRF_DODEFAULT;
            return;
        }
        default:
            *result = CDRF_DODEFAULT;
            return;
        }
    }

    // A locked row never reaches set_compat_fixed: OnListItemChanging
    // already keeps its checkbox at the default, but skipping it here too
    // keeps the intent explicit rather than relying only on that veto.
    void OnOK() override {
        bool changed = false;
        for (int index = 0; index < list_.GetItemCount(); ++index) {
            const int row = static_cast<int>(list_.GetItemData(index));
            const creatures1::common::FixCatalogEntry* entry =
                creatures1::common::find_fix_catalog_entry(row);
            if (entry != nullptr &&
                entry->tier == creatures1::common::FixTier::locked) {
                continue;
            }
            const bool checked = row_checked(list_, index);
            if (checked != creatures1::common::compat_fixed(row)) {
                creatures1::common::set_compat_fixed(row, checked);
                changed = true;
            }
            if (entry != nullptr && entry->choice_count > 0 &&
                pending_choice(row) !=
                    creatures1::common::compat_choice(row)) {
                creatures1::common::set_compat_choice(row, pending_choice(row));
                changed = true;
            }
        }
        if (changed) {
            write_fix_config(fix_config_path());
        }
        CDialog::OnOK();
    }

    DECLARE_MESSAGE_MAP()

private:
    // The choice the window shows for `row`, applied on OK.
    int pending_choice(int row) const {
        const auto found = choices_.find(row);
        return found == choices_.end() ? 1 : found->second;
    }

    int selected_index() {
        POSITION position = list_.GetFirstSelectedItemPosition();
        return position == nullptr ? -1 : list_.GetNextSelectedItem(position);
    }

    void refresh_row(int index) {
        const int row = static_cast<int>(list_.GetItemData(index));
        const creatures1::common::FixCatalogEntry* entry =
            creatures1::common::find_fix_catalog_entry(row);
        if (entry != nullptr) {
            list_.SetItemText(index, 0,
                              row_text(*entry, row_checked(list_, index),
                                       pending_choice(row)));
        }
    }

    // Wider than the template if the longest choice line would not fit:
    // each choice is one line, so it is never cut short.
    void widen_for_choices(CFont* font) {
        if (max_choices_ == 0) {
            return;
        }
        CClientDC dc(this);
        CFont* old_font = dc.SelectObject(font);
        int widest = 0;
        for (std::size_t i = 0; i < creatures1::common::kFixCatalogSize; ++i) {
            const creatures1::common::FixCatalogEntry& entry =
                creatures1::common::kFixCatalog[i];
            for (std::size_t c = 0; c < entry.choice_count; ++c) {
                const CSize size =
                    dc.GetTextExtent(choice_text(entry.choices[c]));
                widest = (std::max)(widest, static_cast<int>(size.cx));
            }
        }
        dc.SelectObject(old_font);
        // The radio circle and the gap after it, with room to spare.
        const int needed = margin_px_ * 2 + choice_indent_px_ + widest +
                           ::GetSystemMetrics(SM_CXMENUCHECK) * 2;
        CRect client;
        GetClientRect(&client);
        if (needed <= client.Width()) {
            return;
        }
        CRect window;
        GetWindowRect(&window);
        SetWindowPos(nullptr, 0, 0,
                     window.Width() + needed - client.Width(),
                     window.Height(),
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        CenterWindow();
    }

    // Shows the selected row's choices, the one it runs marked; greyed while
    // the row is off, since its choice only matters once it is on.  A row
    // without choices leaves the space empty.
    void refresh_choices() {
        if (max_choices_ == 0 ||
            !::IsWindow(choice_caption_.GetSafeHwnd())) {
            return;
        }
        const int index = selected_index();
        const creatures1::common::FixCatalogEntry* entry =
            index < 0 ? nullptr
                      : creatures1::common::find_fix_catalog_entry(
                            static_cast<int>(list_.GetItemData(index)));
        const bool has_choices = entry != nullptr && entry->choice_count > 0;
        const bool enabled = has_choices && row_checked(list_, index);
        if (has_choices) {
            choice_caption_.SetWindowText(CString(entry->choice_caption));
        }
        choice_caption_.ShowWindow(has_choices ? SW_SHOW : SW_HIDE);
        choice_caption_.EnableWindow(enabled);
        for (std::size_t i = 0; i < max_choices_; ++i) {
            CButton& button = choice_buttons_[i];
            const bool used = has_choices && i < entry->choice_count;
            const bool checked =
                used && entry->choices[i].value == pending_choice(entry->row);
            if (used) {
                button.SetWindowText(choice_text(entry->choices[i]));
                button.SetCheck(checked ? BST_CHECKED : BST_UNCHECKED);
            }
            button.ModifyStyle(checked ? 0 : WS_TABSTOP,
                               checked ? WS_TABSTOP : 0);
            button.ShowWindow(used ? SW_SHOW : SW_HIDE);
            button.EnableWindow(used && enabled);
        }
    }

    CWnd* parent_;
    CStatic note_;
    CListCtrl list_;
    CStatic choice_caption_;
    std::array<CButton, kMaxChoices> choice_buttons_;
    std::map<int, int> choices_;  // row -> choice, for rows with choices
    std::size_t max_choices_ = 0;
    int choice_indent_px_ = 0;
    int choice_line_px_ = 0;
    int choice_gap_px_ = 0;
    bool populating_ = false;
    CButton reset_;
    CButton cancel_;
    CButton ok_;
    int margin_px_ = 0;
    int button_width_px_ = 0;
    int button_height_px_ = 0;
    int reset_button_width_px_ = 0;
    int note_height_px_ = 0;
    CSize min_size_{0, 0};
};

BEGIN_MESSAGE_MAP(FixesDialog, CDialog)
    ON_BN_CLICKED(kControlReset, &FixesDialog::OnReset)
    ON_NOTIFY(LVN_ITEMCHANGING, kControlList, &FixesDialog::OnListItemChanging)
    ON_NOTIFY(NM_CUSTOMDRAW, kControlList, &FixesDialog::OnListCustomDraw)
    ON_NOTIFY(LVN_ITEMCHANGED, kControlList, &FixesDialog::OnListItemChanged)
    ON_CONTROL_RANGE(BN_CLICKED, kControlChoiceFirst,
                     kControlChoiceFirst + kMaxChoices - 1,
                     &FixesDialog::OnChoiceClicked)
    ON_WM_SIZE()
    ON_WM_GETMINMAXINFO()
END_MESSAGE_MAP()

} // namespace

void show_fixes_dialog(CWnd* parent) {
    FixesDialog dialog(parent);
    dialog.run();
}

} // namespace creatures1::platform

#endif // LC_COMPAT_RUNTIME
