#ifndef __MESSAGE_HANDLER_H
#define __MESSAGE_HANDLER_H

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Logger.h"

namespace utils
{

class EventData
{
public:
    EventData() = delete;
    // Create an event with only a message id
    explicit EventData(uint32_t message_id);
    // Create an event with id, sequence number, result code, payload and source name
    EventData(int32_t message_id, int32_t seq, int32_t result, const std::string& payload, const std::string& source);
    // Destroy the event
    virtual ~EventData();
    // Return the message id of the event
    int get_message_id() const;
    uint32_t delay_time;
    int32_t seq;
    int32_t result;
    std::string payload;
    std::string source;

protected:
    int message_id_;
};

using EventHandler = std::function<void(std::shared_ptr<EventData>)>;

class MessageHandler
{
public:
    // Create a stopped handler with one worker thread to be started by start()
    MessageHandler();
    // Stop the worker and join it
    ~MessageHandler();
    MessageHandler(const MessageHandler&) = delete;
    MessageHandler& operator=(const MessageHandler&) = delete;
    // Start the worker thread, does nothing when it is already running
    void start();
    // Stop the worker and join it, only sets the stop flag when called from the worker itself
    void stop();
    // Same as start(), kept for the old API
    void start_thread_pool();
    // Same as stop(), kept for the old API
    void stop_thread_pool();
    // Queue an event to be handled after delay_ms milliseconds
    void add_event_data(std::shared_ptr<EventData> event_data, const uint32_t delay_ms = 0);
    // Set the function called on the worker for every event
    void register_event_handler(EventHandler handler);
    // Remove all queued events with this message id, returns how many were removed
    size_t cancel_events(int message_id);
    // Remove all queued events with this message id and sequence number, returns how many were removed
    size_t cancel_events(int message_id, int32_t seq);
    // Log the number of queued events
    void log_queue_size();
    // Return true when the caller runs on the worker thread
    bool is_worker_thread() const;
    // Return the process wide handler
    static MessageHandler* get_instance();

private:
    struct QueueItem
    {
        std::chrono::steady_clock::time_point due;
        uint64_t order;
        std::shared_ptr<EventData> event;
    };
    struct LaterFirst
    {
        // Order the heap by due time, then by insertion order
        bool operator()(const QueueItem& a, const QueueItem& b) const
        {
            if (a.due != b.due)
            {
                return a.due > b.due;
            }
            return a.order > b.order;
        }
    };
    // Wait for due events and call the handler outside the lock until stopped
    void run_worker();
    // Call the handler for one event and log what it throws
    void dispatch(const EventHandler& handler, const std::shared_ptr<EventData>& event);
    // Remove queued events matching the predicate and rebuild the heap, caller holds mutex_
    size_t remove_if_locked(const std::function<bool(const EventData&)>& match);

    std::mutex lifecycle_mutex_;
    std::thread worker_;
    mutable std::mutex mutex_;
    std::condition_variable condition_;
    std::vector<QueueItem> queue_;
    uint64_t next_order_;
    EventHandler event_handler_;
    std::atomic<bool> stop_;
    std::atomic<bool> running_;
    std::thread::id worker_id_;
};

}

#endif
