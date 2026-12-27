#include <unistd.h>

#include <cstdlib>
#include <thread>

#include <binder/IPCThreadState.h>
#include <binder/IServiceManager.h>
#include <binder/ProcessState.h>

#include "OtaMgrSrv.h"
#include "SignalWaiter.h"

namespace
{
const char* const kLogTag = "Main";
}

static const char* const kDefaultUartDevice = "/dev/serial0";

static bool register_service(const android::sp<OtaMgrSrv>& service)
{
    android::status_t added = android::defaultServiceManager()->addService(android::String16(svc::name::kOta), service);
    if (added != android::NO_ERROR)
    {
        printLog_E("addService %s failed: %d", svc::name::kOta, added);
        return false;
    }
    return true;
}

static void start_signal_thread(const android::sp<OtaMgrSrv>& service, const sigset_t& signals)
{
    std::thread signal_thread(
        [service, signals]()
        {
            int sig = utils::wait_termination_signal(signals);
            printLog_I("OtaMgrSrv received signal %d, stopping", sig);
            service->stop();
            _exit(sig < 0 ? EXIT_FAILURE : EXIT_SUCCESS);
        });
    signal_thread.detach();
}

int main(int argc, char* argv[])
{
    sigset_t signals;
    if (!utils::block_termination_signals(signals))
    {
        return EXIT_FAILURE;
    }
    const std::string device = argc > 1 ? argv[1] : kDefaultUartDevice;
    printLog_I("Start OtaMgrSrv on %s", device.c_str());

    android::sp<OtaMgrSrv> service = new OtaMgrSrv(device);
    if (!service->start())
    {
        printLog_E("OtaMgrSrv cannot start");
        return EXIT_FAILURE;
    }
    if (!register_service(service))
    {
        service->stop();
        return EXIT_FAILURE;
    }
    start_signal_thread(service, signals);

    android::ProcessState::self()->startThreadPool();
    android::IPCThreadState::self()->joinThreadPool();
    printLog_E("OtaMgrSrv binder thread pool exited");
    service->stop();
    return EXIT_FAILURE;
}
