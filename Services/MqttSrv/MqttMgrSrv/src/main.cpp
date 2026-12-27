#include <unistd.h>

#include <cstdlib>
#include <thread>

#include <binder/IPCThreadState.h>
#include <binder/IServiceManager.h>
#include <binder/ProcessState.h>

#include "MqttMgrSrv.h"
#include "SignalWaiter.h"

namespace
{
const char* const kLogTag = "Main";
}

static bool register_service(const android::sp<MqttMgrSrv>& service)
{
    android::status_t added =
        android::defaultServiceManager()->addService(android::String16(svc::name::kMqtt), service);
    if (added != android::NO_ERROR)
    {
        printLog_E("addService %s failed: %d", svc::name::kMqtt, added);
        return false;
    }
    return true;
}

static void start_signal_thread(const android::sp<MqttMgrSrv>& service, const sigset_t& signals)
{
    std::thread signal_thread(
        [service, signals]()
        {
            int sig = utils::wait_termination_signal(signals);
            printLog_I("MqttMgrSrv received signal %d, stopping", sig);
            service->stop();
            _exit(sig < 0 ? EXIT_FAILURE : EXIT_SUCCESS);
        });
    signal_thread.detach();
}

int main(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    sigset_t signals;
    if (!utils::block_termination_signals(signals))
    {
        return EXIT_FAILURE;
    }
    printLog_I("Start MqttMgrSrv");

    android::sp<MqttMgrSrv> service = new MqttMgrSrv();
    if (!service->start())
    {
        printLog_E("MqttMgrSrv cannot start");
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
    printLog_E("MqttMgrSrv binder thread pool exited");
    service->stop();
    return EXIT_FAILURE;
}
