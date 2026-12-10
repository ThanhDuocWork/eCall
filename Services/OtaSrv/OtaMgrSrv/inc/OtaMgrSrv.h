#ifndef _OTA_MGR_SRV_H_
#define _OTA_MGR_SRV_H_

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "OtaCodec.h"
#include "ServiceBase.h"
#include "UartPort.h"

class OtaMgrSrv : public svc::ServiceBase
{
public:
    // Create the service bound to a UART device path
    explicit OtaMgrSrv(const std::string& device);

    // Stop the threads and close the UART
    ~OtaMgrSrv();

protected:
    // Return true for OTA_TRIGGER, OTA_GET_STATUS, OTA_CONFIRM and OTA_ABORT
    bool supports_command(int32_t id) const override;

    // Check the UART state and the command payload on the binder thread
    int32_t validate_command(int32_t id, const utils::JsonPayload& payload) override;

    // Queue a 3xx UART request or send a 5xx frame on the worker
    void handle_command(const svc::CommandEvent& command) override;

    // Handle received frames, CRC errors and response timeouts on the worker
    void handle_internal_event(const utils::EventData& event) override;

    // Open the UART and start the receive thread
    bool on_start() override;

    // Stop the receive thread and close the UART
    void on_stop() override;

private:
    enum InternalEvent : int32_t
    {
        EV_UART_FRAME = 901,
        EV_RESPONSE_TIMEOUT = 902,
        EV_UART_CRC_ERROR = 903
    };

    typedef void (OtaMgrSrv::*InternalEventHandler)(const utils::EventData& event);
    typedef void (OtaMgrSrv::*ResponseHandler)(const std::vector<uint8_t>& payload);

    // Read bytes from the UART, reopen it when needed and post decoded frames to the worker
    void rx_loop();

    // Reopen a closed UART after the reopen interval, false when it is still closed or the thread is stopping
    bool ensure_uart_open(ota::FrameParser& parser);

    // Read one chunk from the UART and feed it to the parser, closing the UART on a read error
    void read_uart(ota::FrameParser& parser);

    // Post every decoded parser event to the worker and log dropped frames
    void post_parser_events(ota::FrameParser& parser);

    // Wait up to timeout_ms or until the receive thread is stopped, true when stopped
    bool wait_for_stop(int timeout_ms);

    // Finish the pending OTA_TRIGGER and every queued one with NACK {"aborted":true} before an OTA_ABORT
    void abort_triggers();

    // Start the next queued UART request when none is pending
    void pump_queue();

    // Encode a queued request, make it pending and send its first attempt
    void start_request(const std::shared_ptr<svc::CommandEvent>& request);

    // Write the pending request frame and arm the response timeout, false on write failure
    bool send_attempt();

    // Answer the pending request, disarm its timeout and clear it
    void finish_pending(int32_t result, const std::string& payload);

    // Return the TIMEOUT payload: attempts and, for GET_STATUS, the cached MCU status
    std::string timeout_payload() const;

    // Handle a worker event carrying a received frame
    void on_uart_frame_event(const utils::EventData& event);

    // Handle a worker event for the response timeout of an attempt
    void on_response_timeout_event(const utils::EventData& event);

    // Handle a worker event for a frame dropped with a bad CRC
    void on_uart_crc_error_event(const utils::EventData& event);

    // Handle the response timeout of attempt token
    void handle_response_timeout(int32_t token);

    // Dispatch one decoded frame
    void handle_frame(uint8_t cmd, const std::vector<uint8_t>& payload);

    // Dispatch a 0xBN response frame to the handler of its command
    void handle_response_frame(uint8_t cmd, const std::vector<uint8_t>& payload);

    // Answer the pending OTA_TRIGGER with the MCU result
    void handle_trigger_response(const std::vector<uint8_t>& payload);

    // Answer the pending OTA_CONFIRM with the MCU result
    void handle_confirm_response(const std::vector<uint8_t>& payload);

    // Cache the GET_STATUS response and answer the pending request with it
    void handle_status_response(const std::vector<uint8_t>& payload);

    // Answer the pending request with BAD_PAYLOAD for an empty response of name
    void reject_empty_response(const char* name);

    // Handle an MCU_STATUS frame: cache it and notify receivers (no ACK)
    void handle_mcu_status(const std::vector<uint8_t>& payload);

    // Handle a NACK frame for the pending request
    void handle_nack(const std::vector<uint8_t>& payload);

    // Encode and write a frame, false on failure
    bool write_frame(uint8_t cmd, const std::vector<uint8_t>& payload);

    // Send a NACK frame for cmd with reason
    void send_nack(uint8_t cmd, uint8_t reason);

    // Convert an MCU status to the 701/302 JSON payload
    static std::string status_to_json(const ota::McuStatus& status);

    std::string device_;
    ota::UartPort uart_;
    std::thread rx_thread_;
    std::atomic<bool> rx_running_;
    std::mutex stop_mutex_;
    std::condition_variable stop_cv_;

    std::deque<std::shared_ptr<svc::CommandEvent>> queue_;
    std::shared_ptr<svc::CommandEvent> pending_;
    uint8_t pending_cmd_;
    std::vector<uint8_t> pending_frame_;
    int attempts_;
    int32_t token_;

    bool has_status_;
    ota::McuStatus last_status_;
};

#endif
