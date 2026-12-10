#include "../inc/MessageHandler.h"

using utils::EventData;
using utils::MessageHandler;

void print_message(std::shared_ptr<EventData> event);

int main()
{
    MessageHandler handler;
    handler.register_event_handler(
        [](std::shared_ptr<EventData> event)
        {
            if (event != nullptr)
            {
                printf("HELLO ");
                std::cout << event->get_message_id() << std::endl;
            }
        });
    handler.start_thread_pool();
    std::shared_ptr<EventData> event_data = std::make_shared<EventData>(2);
    handler.add_event_data(event_data);

    for (size_t i = 0; i < 1; i++)
    {
        std::cout << "Start loop" << std::endl;
        std::cout << "End loop" << std::endl;
    }

    std::this_thread::sleep_for(std::chrono::seconds(1));

    handler.stop_thread_pool();

    return 0;
}

void print_message(std::shared_ptr<EventData> event)
{
    if (event != nullptr)
    {
        std::cout << event->get_message_id() << std::endl;
    }
}
