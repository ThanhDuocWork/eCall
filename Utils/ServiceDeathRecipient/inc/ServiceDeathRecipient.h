#ifndef SERVICE_DEATH_RECIPIENT_H
#define SERVICE_DEATH_RECIPIENT_H
#include <binder/IPCThreadState.h>
#include <binder/IServiceManager.h>
#include <binder/ProcessState.h>
#include <functional>

namespace utils
{

class ServiceDeathRecipient : public android::IBinder::DeathRecipient
{
public:
    // Store the callback run when the watched binder dies
    explicit ServiceDeathRecipient(const std::function<void(const android::wp<android::IBinder>& who)> on_binder_died)
        : on_binder_died_(on_binder_died)
    {
    }

    // Forward the death notification to the callback
    virtual void binderDied(const android::wp<android::IBinder>& who) override
    {
        on_binder_died_(who);
    }

private:
    std::function<void(const android::wp<android::IBinder>& who)> on_binder_died_;
};

}

#endif
