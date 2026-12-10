#ifndef _IAPPLICATION_H
#define _IAPPLICATION_H

namespace utils
{
class IApplication
{
public:
    // Called once before waiting for a termination signal
    virtual void on_create() = 0;
    // Called once when SIGINT or SIGTERM is received
    virtual void on_destroy() = 0;
    // Called once right after on_create
    virtual void on_boot_completed() = 0;
    // Create the application
    IApplication() = default;
    // Destroy the application
    virtual ~IApplication() = default;
};

}

#endif
