// Tip of the Day's TipTimeStamp (CTipDlg::CTipDlg 0x00443620): the tips
// file's modification time as _ctime64_s text with the trailing white space
// trimmed (CString::TrimRight).  A stored value that differs starts the tips
// again from the top; an equal one resumes at TipFilePos.  CE and LC share
// the registry key, so LC must store the same text as CE.

#include "ui/tip_dialog.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace ui = creatures1::ui;

namespace {

constexpr const char* kStamp = "Wed Dec 16 18:12:50 2026";

class File final : public ui::TipFile {
public:
    std::string stamp;
    std::int32_t* seeked_to;

    File(std::string stamp_text, std::int32_t* seek_record)
        : stamp(std::move(stamp_text)), seeked_to(seek_record) {}
    bool read_line(std::string& line) override {
        line = "A tip.";
        return true;
    }
    bool rewind() override { return true; }
    bool seek(std::int32_t position) override {
        *seeked_to = position;
        return true;
    }
    std::int32_t position() const override { return *seeked_to; }
    std::string modification_timestamp() const override { return stamp; }
};

class Platform final : public ui::TipDialogPlatform {
public:
    std::map<std::string, std::uint32_t> dwords;
    std::map<std::string, std::string> strings;
    std::vector<std::string> string_writes;
    std::string file_stamp = kStamp;
    mutable std::int32_t seeked_to = -1;

    bool read_registry_dword(std::string_view name, std::uint32_t& value) const override {
        const auto found = dwords.find(std::string(name));
        if (found == dwords.end()) {
            return false;
        }
        value = found->second;
        return true;
    }
    void write_registry_dword(std::string_view name, std::uint32_t value) override {
        dwords[std::string(name)] = value;
    }
    bool read_registry_string(std::string_view name, std::string& value) const override {
        const auto found = strings.find(std::string(name));
        if (found == strings.end()) {
            return false;
        }
        value = found->second;
        return true;
    }
    void write_registry_string(std::string_view name, std::string_view value) override {
        strings[std::string(name)] = value;
        string_writes.emplace_back(value);
    }
    std::string primary_resource_directory() const override { return "C:\\Creatures\\"; }
    std::unique_ptr<ui::TipFile> open_tips_file(std::string_view) const override {
        return std::make_unique<File>(file_stamp, &seeked_to);
    }
    std::string load_string(std::uint32_t) const override { return {}; }
    void show_resource_message(std::uint32_t) override { assert(false); }
    void update_data(bool) override {}
    void forward_default_timer() override {}
    bool is_tip_control(std::uint32_t) const override { return false; }
    void use_tip_control_brush() override {}
    void forward_default_control_color() override {}
    void paint_tip(std::string_view, void*) override {}
    int show_modal(ui::TipDialog&) override { return 0; }
    void close_dialog() override {}
};

void test_ctime_text_is_trimmed_on_the_right() {
    assert(ui::tip_timestamp_from_ctime("Wed Dec 16 18:12:50 2026\n") == kStamp);
    // The day is padded to three columns; inner spaces stay.
    assert(ui::tip_timestamp_from_ctime("Sun Dec  6 09:05:01 2026\n") ==
           "Sun Dec  6 09:05:01 2026");
    assert(ui::tip_timestamp_from_ctime(" Wed Dec 16 18:12:50 2026 \t\r\n") ==
           " Wed Dec 16 18:12:50 2026");
    assert(ui::tip_timestamp_from_ctime(kStamp) == kStamp);
    // A failed _ctime64_s leaves an empty buffer.
    assert(ui::tip_timestamp_from_ctime("").empty());
    assert(ui::tip_timestamp_from_ctime("\n").empty());
}

void test_crt_ctime_format() {
    // The C library's ctime has the format the original stores.
    setenv("TZ", "UTC0", 1);
    tzset();
    const std::time_t dec16 = 1797444770;  // 2026-12-16 18:12:50 UTC
    assert(ui::tip_timestamp_from_ctime(std::ctime(&dec16)) == kStamp);
    const std::time_t dec6 = 1796547901;  // 2026-12-06 09:05:01 UTC
    assert(ui::tip_timestamp_from_ctime(std::ctime(&dec6)) == "Sun Dec  6 09:05:01 2026");
}

void test_a_stamp_written_by_the_original_resumes_the_tips() {
    Platform platform;
    platform.dwords["TipFilePos"] = 1234;
    platform.strings["TipTimeStamp"] = kStamp;
    {
        ui::TipDialog dialog(platform);
        assert(platform.seeked_to == 1234);
        assert(platform.string_writes.empty());
    }
    assert(platform.dwords["TipFilePos"] == 1234);
}

void test_a_different_stamp_starts_from_the_top() {
    Platform platform;
    platform.dwords["TipFilePos"] = 1234;
    platform.strings["TipTimeStamp"] = "30961234:2851866752";  // LC's earlier FILETIME text
    {
        ui::TipDialog dialog(platform);
        assert(platform.seeked_to == 0);
    }
    assert(platform.strings["TipTimeStamp"] == kStamp);
}

void test_a_missing_stamp_is_written_as_null_then_replaced() {
    Platform platform;
    {
        ui::TipDialog dialog(platform);
        assert(platform.seeked_to == 0);
    }
    assert((platform.string_writes == std::vector<std::string>{"NULL", kStamp}));
    assert(platform.dwords["TipFilePos"] == 0);
}

}  // namespace

int main() {
    test_ctime_text_is_trimmed_on_the_right();
    test_crt_ctime_format();
    test_a_stamp_written_by_the_original_resumes_the_tips();
    test_a_different_stamp_starts_from_the_top();
    test_a_missing_stamp_is_written_as_null_then_replaced();
    std::puts("c1_tip_dialog_timestamp_test passed");
    return 0;
}
