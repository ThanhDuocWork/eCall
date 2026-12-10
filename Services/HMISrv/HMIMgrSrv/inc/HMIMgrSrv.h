#ifndef HMI_MNG_SRV_H_
#define HMI_MNG_SRV_H_

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

#include "ServiceBase.h"

class HMIMgrSrv : public svc::ServiceBase
{
public:
    // Create the HMI service reading keys from stdin
    HMIMgrSrv();

    // Stop the stdin thread and the worker
    ~HMIMgrSrv();

protected:
    // Return true for HMI_SET_LED_PATTERN
    bool supports_command(int32_t id) const override;

    // Require a "pattern" string for HMI_SET_LED_PATTERN
    int32_t validate_command(int32_t id, const utils::JsonPayload& payload) override;

    // Apply a LED pattern request on the worker
    void handle_command(const svc::CommandEvent& command) override;

    // Forward a key read from stdin to every receiver as HMI_KEY
    void handle_internal_event(const utils::EventData& event) override;

    // Start the stdin thread
    bool on_start() override;

    // Stop and join the stdin thread
    void on_stop() override;

private:
    enum InternalEvent : int32_t
    {
        EV_KEY_READ = 931
    };

    enum InputStatus
    {
        INPUT_READY,
        INPUT_RETRY,
        INPUT_STOP
    };

    // Poll stdin, split it into lines and post each non-empty line to the worker until stopped
    void input_loop();

    // Wait up to the poll timeout for stdin to become readable
    InputStatus wait_for_input();

    // Read the available stdin bytes into pending and post its complete lines
    InputStatus read_input(std::string& pending);

    // Post every complete line of pending and keep the unfinished rest
    void post_complete_lines(std::string& pending);

    // Post one line as a key event after trimming spaces
    void post_line(const std::string& line);

    std::thread input_thread_;
    std::atomic<bool> input_running_;
};

#endif
