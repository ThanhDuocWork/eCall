#include "ApplicationBase.h"
#include "SignalWaiter.h"

namespace
{
const char* const kLogTag = "ApplicationBase";
}

namespace utils
{

ApplicationBase::ApplicationBase() : app_(nullptr)
{
}

void ApplicationBase::on_create()
{
    printLog_I("Create Application");
}

void ApplicationBase::on_destroy()
{
    printLog_I("Destroy Application");
}

void ApplicationBase::on_boot_completed()
{
    printLog_I("Boot Completed");
}

ApplicationBase* ApplicationBase::create_application(IApplication* new_app)
{
    static ApplicationBase* app = new ApplicationBase();
    app->app_ = new_app;
    return app;
}

int ApplicationBase::run()
{
    if (app_ == nullptr)
    {
        printLog_E("No application to run");
        return 1;
    }
    sigset_t signals;
    if (!block_termination_signals(signals))
    {
        return 1;
    }
    app_->on_create();
    app_->on_boot_completed();
    int sig = wait_termination_signal(signals);
    printLog_I("Received signal %d, shutting down", sig);
    app_->on_destroy();
    return sig < 0 ? 1 : 0;
}

}
