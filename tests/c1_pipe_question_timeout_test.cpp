// The pipe server's 30 s limit on a kit's command, and the time a question to
// the player takes (original-bugs.md row 113).
//
// A `scrp` that would replace a script asks the player first, inside the
// command.  The original gives up after 30 s whether or not the question is
// still open.  The expectations follow LC_FIX(113), so the native build
// (-DLC_NATIVE_MODE) checks the original's way.

#include "common/compat.hpp"
#include "scripting/macro_holder.hpp"
#include "scripting/pipe_server.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

namespace s = creatures1::scripting;

namespace {

// One client that sends one command.  The command takes `busy_ms`, and has a
// question open from `question_from` to `question_to`; the clock moves only
// while the server waits.
class ClockHost final : public s::PipeServerHost {
public:
    std::uint32_t now = 0;
    std::uint32_t busy_ms = 0;
    std::uint32_t question_from = 0;
    std::uint32_t question_to = 0;
    std::uint32_t stop_at = 0xffffffffu;
    std::string reply;

    bool post_pipe_command(s::PipeServerCommandHandle* posted) override {
        command_ = *posted;
        delete posted;
        return true;
    }
    s::CommandWaitResult wait_for_pipe_command(std::uint32_t ms) override {
        const std::uint32_t end = now + ms;
        if (stop_at <= end) {
            now = stop_at;
            stopped_ = true;
            return s::CommandWaitResult::stop_requested;
        }
        if (busy_ms <= end) {
            now = busy_ms;
            command_->response = "OK";
            command_->completed = true;
            return s::CommandWaitResult::completed;
        }
        now = end;
        return s::CommandWaitResult::timed_out;
    }
    bool question_open() const override {
        return now >= question_from && now < question_to;
    }
    s::PipeReadResult read_overlapped(s::PipeHandle, char* destination,
                                      std::size_t, s::PipeHandle,
                                      std::uint32_t& bytes_read) override {
        s::PipeReadResult result;
        if (served_) {
            result.disconnected = true;
            return result;
        }
        served_ = true;
        constexpr char kCommand[] = "EXECUTEMACRO\x1e" "4\x1e" "scrp 2 1 1 1,endm";
        std::memcpy(destination, kCommand, sizeof(kCommand));
        bytes_read = sizeof(kCommand);
        result.succeeded = true;
        return result;
    }
    s::PipeWriteResult write(s::PipeHandle, const char* bytes,
                             std::size_t) override {
        reply = bytes;
        s::PipeWriteResult result;
        result.succeeded = true;
        return result;
    }
    s::PipeConnectResult connect_named_pipe(s::PipeHandle,
                                            s::PipeHandle) override {
        s::PipeConnectResult result;
        result.connected = true;
        return result;
    }

    bool exchange_running_state(bool) override { return true; }
    s::PipeHandle stop_event() const override { return 1; }
    bool stop_requested() const override { return stopped_ || !reply.empty(); }
    s::PipeHandle command_done_event() const override { return 2; }
    s::PipeHandle take_worker_thread_handle() override { return 0; }
    void signal_event(s::PipeHandle) override {}
    s::WorkerWaitResult wait_for_worker_or_messages(s::PipeHandle,
                                                    std::uint32_t) override {
        return s::WorkerWaitResult::worker_finished;
    }
    void pump_window_messages() override {}
    void discard_pipe_messages() override {}
    s::PipeHandle create_named_pipe(
        const s::NamedPipeConfiguration&) override { return 3; }
    s::PipeHandle create_pipe_connect_event() override { return 4; }
    s::PipeConnectWaitResult wait_for_pipe_or_stop(s::PipeHandle,
                                                   s::PipeHandle) override {
        return s::PipeConnectWaitResult::client_connected;
    }
    void cancel_pipe_io(s::PipeHandle) override {}
    void disconnect_named_pipe(s::PipeHandle) override {}
    bool main_frame_available() const override { return true; }
    bool main_window_available() const override { return true; }
    bool debug_console_exists() const override { return false; }
    void log(std::string_view) override {}
    void close_handle(s::PipeHandle) override {}
    std::unique_ptr<s::MacroHolder> create_macro_holder(
        s::MacroExecutionMode) override { return nullptr; }
    creatures1::objects::Object* selected_creature() const override {
        return nullptr;
    }
    bool shutdown_embedded_kit_tool(std::uint32_t) override { return false; }
    s::PipeHandle create_manual_reset_event() override { return 5; }
    s::ClientWaitResult wait_for_client_or_stop(s::PipeHandle,
                                                s::PipeHandle) override {
        return s::ClientWaitResult::stop_requested;
    }
    void cancel_read(s::PipeHandle) override {}
    s::PipeReadResult complete_overlapped_read(s::PipeHandle, s::PipeHandle,
                                               std::uint32_t&) override {
        return {};
    }
    void flush(s::PipeHandle) override {}

private:
    s::PipeServerCommandHandle command_;
    bool served_ = false;
    bool stopped_ = false;
};

const std::string kTimedOut = "ERROR\x1e" "Command timed out";

void run(ClockHost& host) {
    s::PipeServer server(host);
    server.run_worker();
}

} // namespace

int main() {
    const bool fixed = LC_FIX(113);

    // Done in time, and just in time.
    for (const std::uint32_t busy : {0u, 500u, 29999u, 30000u}) {
        ClockHost host;
        host.busy_ms = busy;
        run(host);
        assert(host.reply == "OK");
    }
    // Stuck with no question: given up after 30 s, fixed or not.
    {
        ClockHost host;
        host.busy_ms = 30001;
        run(host);
        assert(host.reply == kTimedOut && host.now == 30000);
    }
    // A question open for ten minutes.
    {
        ClockHost host;
        host.question_from = 100;
        host.question_to = 600000;
        host.busy_ms = 600100;
        run(host);
        assert(host.reply == (fixed ? std::string("OK") : kTimedOut));
    }
    // Answered just before the limit: the rest of the command gets its time.
    {
        ClockHost host;
        host.question_from = 100;
        host.question_to = 29900;
        host.busy_ms = 30100;
        run(host);
        assert(host.reply == (fixed ? std::string("OK") : kTimedOut));
    }
    // Stuck after the answer: 30 s from the last look at the question.
    {
        ClockHost host;
        host.question_from = 0;
        host.question_to = 60500;
        host.busy_ms = 1000000;
        run(host);
        assert(host.reply == kTimedOut);
        assert(host.now == (fixed ? 90000u : 30000u));
    }
    // The game closes while the question is open.
    {
        ClockHost host;
        host.question_to = 600000;
        host.busy_ms = 600100;
        host.stop_at = 20000;
        run(host);
        assert(host.reply == "ERROR\x1e" "Server is shutting down");
    }

    std::puts("c1_pipe_question_timeout_test: ok");
    return 0;
}
