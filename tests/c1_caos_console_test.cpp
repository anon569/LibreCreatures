// The CAOS console's command line (CAOSConsoleDlg): SubmitCommandText
// 0x0040f1f0 trims the command, keeps the last 50 distinct commands, echoes
// the command as "> %s\r\n", appends the result and empties the command
// line; ClearCommandInput 0x0040f1c0 (OnCancel, Escape) only empties it.

#include "ui/caos_console.hpp"

#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

namespace ui = creatures1::ui;

namespace {

class Host final : public ui::CaosConsoleHost {
public:
    std::string input;
    std::string output;
    std::vector<std::string> executed;
    ui::CaosExecutionResult result{true, "0"};
    int focus_count = 0;

    void initialise_base_dialog(ui::CaosConsoleState&) override {}
    ui::CaosRect client_rect() const override { return {}; }
    bool control_exists(ui::CaosControl) const override { return true; }
    ui::CaosRect control_screen_rect(ui::CaosControl) const override { return {}; }
    ui::CaosRect screen_to_client(ui::CaosRect rect) const override { return rect; }
    ui::CaosRect dialog_screen_rect() const override { return {}; }
    bool main_window_client_rect_in_screen(ui::CaosRect&) const override { return false; }
    void position_dialog(long, long) override {}
    void set_always_on_top_checked(bool) override {}
    void apply_always_on_top(bool) override {}
    void focus_command_input() override { ++focus_count; }

    std::string command_input_text() const override { return input; }
    ui::CaosExecutionResult execute_command(std::string_view command) override {
        executed.emplace_back(command);
        return result;
    }

    void set_control_text(ui::CaosControl control, std::string_view text) override {
        if (control == ui::CaosControl::command_input) {
            input = text;
        } else if (control == ui::CaosControl::output) {
            output = text;
        }
    }
    std::size_t output_text_length() const override { return output.size(); }
    std::string output_text() const override { return output; }
    void select_output(std::size_t start, std::size_t end) override {
        assert(start == output.size() && end == output.size());
    }
    void replace_output_selection(std::string_view text) override { output += text; }
    void move_output_caret_to_end() override {}

    void set_control_position(ui::CaosControl, long, long, long, long, unsigned) override {}
    void invalidate_dialog() override {}
    void set_minimum_tracking_size(long, long) override {}
    void default_window_message() override {}
    void handle_console_shortcut() override {}
    bool default_pre_translate(const ui::CaosKeyMessage&) override { return false; }
};

void test_submit_echoes_the_command_with_a_prompt() {
    ui::CaosConsoleState state;
    Host host;
    host.input = "dde: putv hour";
    ui::submit_caos_command(state, host);
    assert(host.output == "> dde: putv hour\r\n0\r\n");
    assert(host.executed == std::vector<std::string>{"dde: putv hour"});
    assert(host.input.empty());
    assert(host.focus_count == 1);

    // Leading and trailing white space is trimmed before the echo and the run.
    host.input = "  \tdde: putv mins \r\n";
    host.result = {true, ""};
    ui::submit_caos_command(state, host);
    assert(host.output == "> dde: putv hour\r\n0\r\n> dde: putv mins\r\nOK\r\n");
    assert(host.executed.back() == "dde: putv mins");

    // A failed command is echoed too, then its error.
    host.input = "bogus";
    host.result = {false, "Unknown command"};
    ui::submit_caos_command(state, host);
    assert(host.output.ends_with("> bogus\r\nError: Unknown command\r\n"));
}

void test_submit_ignores_an_empty_command_line() {
    ui::CaosConsoleState state;
    Host host;
    host.input = " \t ";
    ui::submit_caos_command(state, host);
    assert(host.output.empty());
    assert(host.executed.empty());
    assert(host.input == " \t ");
    assert(host.focus_count == 0);
    assert(state.command_history.empty());
}

void test_history_keeps_the_last_fifty_distinct_commands() {
    ui::CaosConsoleState state;
    Host host;
    host.input = "a";
    ui::submit_caos_command(state, host);
    host.input = "a";
    ui::submit_caos_command(state, host);
    assert(state.command_history == std::vector<std::string>{"a"});
    assert(host.executed.size() == 2);

    for (int i = 0; i < 60; ++i) {
        host.input = "c" + std::to_string(i);
        ui::submit_caos_command(state, host);
    }
    assert(state.command_history.size() == 50);
    assert(state.command_history.front() == "c10");
    assert(state.command_history.back() == "c59");
    assert(state.history_selected_index == 50);
}

void test_clear_command_input_keeps_the_output() {
    ui::CaosConsoleState state;
    Host host;
    host.input = "dde: putv hour";
    ui::submit_caos_command(state, host);
    const std::string output = host.output;
    host.input = "abc def";
    ui::clear_caos_command_input(host);
    assert(host.input.empty());
    assert(host.output == output);
}

}  // namespace

int main() {
    test_submit_echoes_the_command_with_a_prompt();
    test_submit_ignores_an_empty_command_line();
    test_history_keeps_the_last_fifty_distinct_commands();
    test_clear_command_input_keeps_the_output();
    std::puts("c1_caos_console_test passed");
    return 0;
}
