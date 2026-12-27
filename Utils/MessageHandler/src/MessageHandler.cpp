#include "MessageHandler.h"

#include <algorithm>
#include <exception>
#include <system_error>

namespace
{
const char* const kLogTag = "MessageHandler";
}

namespace utils
{

EventData::EventData(uint32_t message_id) : delay_time(0), seq(0), result(0), message_id_(static_cast<int>(message_id))
{
}

EventData::EventData(int32_t message_id, int32_t seq_value, int32_t result_value, const std::string& payload_value,
                     const std::string& source_value)
    : delay_time(0), seq(seq_value), result(result_value), payload(payload_value), source(source_value),
      message_id_(message_id)
{
}

EventData::~EventData()
{
}

int EventData::get_message_id() const
{
    return message_id_;
}

MessageHandler::MessageHandler() : next_order_(0), stop_(false), running_(false)
{
}

MessageHandler::~MessageHandler()
{
    stop();
    std::lock_guard<std::mutex> lifecycle(lifecycle_mutex_);
    if (worker_.joinable())
    {
        worker_.detach();
    }
}

void MessageHandler::start()
{
    std::lock_guard<std::mutex> lifecycle(lifecycle_mutex_);
    if (running_ && !stop_)
    {
        return;
    }
    if (worker_.joinable())
    {
        if (is_worker_thread())
        {
            printLog_W("start() called from the stopping worker, ignored");
            return;
        }
        worker_.join();
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = false;
    }
    try
    {
        worker_ = std::thread(&MessageHandler::run_worker, this);
    }
    catch (const std::system_error& e)
    {
        printLog_E("Cannot start worker thread: %s", e.what());
        return;
    }
    running_ = true;
}

void MessageHandler::stop()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    condition_.notify_all();
    if (is_worker_thread())
    {
        return;
    }
    std::lock_guard<std::mutex> lifecycle(lifecycle_mutex_);
    if (worker_.joinable())
    {
        worker_.join();
    }
    running_ = false;
}

void MessageHandler::start_thread_pool()
{
    start();
}

void MessageHandler::stop_thread_pool()
{
    stop();
}

void MessageHandler::add_event_data(std::shared_ptr<EventData> event_data, const uint32_t delay_ms)
{
    if (event_data == nullptr)
    {
        printLog_W("Ignore null event");
        return;
    }
    event_data->delay_time = delay_ms;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        QueueItem item;
        item.due = std::chrono::steady_clock::now() + std::chrono::milliseconds(delay_ms);
        item.order = next_order_++;
        item.event = event_data;
        queue_.push_back(item);
        std::push_heap(queue_.begin(), queue_.end(), LaterFirst());
    }
    condition_.notify_one();
}

void MessageHandler::register_event_handler(EventHandler handler)
{
    std::lock_guard<std::mutex> lock(mutex_);
    event_handler_ = handler;
}

size_t MessageHandler::remove_if_locked(const std::function<bool(const EventData&)>& match)
{
    const size_t before = queue_.size();
    queue_.erase(std::remove_if(queue_.begin(), queue_.end(), [&match](const QueueItem& item)
                                { return item.event != nullptr && match(*item.event); }),
                 queue_.end());
    std::make_heap(queue_.begin(), queue_.end(), LaterFirst());
    return before - queue_.size();
}

size_t MessageHandler::cancel_events(int message_id)
{
    size_t removed = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        removed = remove_if_locked([message_id](const EventData& ev) { return ev.get_message_id() == message_id; });
    }
    condition_.notify_all();
    return removed;
}

size_t MessageHandler::cancel_events(int message_id, int32_t seq_value)
{
    size_t removed = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        removed = remove_if_locked([message_id, seq_value](const EventData& ev)
                                   { return ev.get_message_id() == message_id && ev.seq == seq_value; });
    }
    condition_.notify_all();
    return removed;
}

void MessageHandler::log_queue_size()
{
    std::lock_guard<std::mutex> lock(mutex_);
    printLog_D("Queued events: %zu", queue_.size());
}

bool MessageHandler::is_worker_thread() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return worker_id_ == std::this_thread::get_id();
}

void MessageHandler::dispatch(const EventHandler& handler, const std::shared_ptr<EventData>& event)
{
    if (!handler)
    {
        printLog_W("No handler registered, drop event %d", event->get_message_id());
        return;
    }
    try
    {
        handler(event);
    }
    catch (const std::exception& e)
    {
        printLog_E("Event %d handler threw: %s", event->get_message_id(), e.what());
    }
}

void MessageHandler::run_worker()
{
    std::unique_lock<std::mutex> lock(mutex_);
    worker_id_ = std::this_thread::get_id();
    while (!stop_)
    {
        if (queue_.empty())
        {
            condition_.wait(lock);
            continue;
        }
        const std::chrono::steady_clock::time_point due = queue_.front().due;
        if (std::chrono::steady_clock::now() < due)
        {
            condition_.wait_until(lock, due);
            continue;
        }
        std::pop_heap(queue_.begin(), queue_.end(), LaterFirst());
        std::shared_ptr<EventData> event = queue_.back().event;
        queue_.pop_back();
        EventHandler handler = event_handler_;
        lock.unlock();
        dispatch(handler, event);
        event.reset();
        lock.lock();
    }
    worker_id_ = std::thread::id();
}

MessageHandler* MessageHandler::get_instance()
{
    static MessageHandler* instance = new MessageHandler();
    return instance;
}

}
