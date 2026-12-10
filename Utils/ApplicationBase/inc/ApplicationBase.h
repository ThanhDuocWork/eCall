#ifndef _APPLICATION_BASE_H
#define _APPLICATION_BASE_H
#include <stdint.h>
#include <csignal>
#include "IApplication.h"
#include "Logger.h"

namespace utils
{
class ApplicationBase : public IApplication
{
private:
    IApplication* app_;

public:
    // Create an application wrapper without an application
    ApplicationBase();
    // Log the creation
    virtual void on_create() override;
    // Log the destruction
    virtual void on_destroy() override;
    // Log the boot completion
    virtual void on_boot_completed() override;
    // Return the process application wrapper bound to new_app
    static ApplicationBase* create_application(IApplication* new_app);
    // Block SIGINT/SIGTERM, run on_create and on_boot_completed, wait for a signal, then run on_destroy
    int run();
};

}

#endif
