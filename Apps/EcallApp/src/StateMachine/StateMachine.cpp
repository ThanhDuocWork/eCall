#include "StateMachine.h"

#include "Logger.h"

namespace
{
const char* const kLogTag = "StateMachine";
}

namespace emergency_call
{
namespace
{
constexpr int kMaxCompletionSteps = 8;
constexpr int32_t kNoState = -1;
}

StateMachine::StateMachine(const std::string& name) : name_(name), initial_(kNoState), current_(nullptr)
{
}

void StateMachine::add_state(IState* state)
{
    if (state == nullptr)
    {
        printLog_E("[%s] null state ignored", name_.c_str());
        return;
    }
    states_[state->id()] = state;
}

void StateMachine::add_transition(int32_t from, int32_t to)
{
    transitions_[from].insert(to);
}

void StateMachine::add_transitions(const Transition* transitions, size_t count)
{
    for (size_t i = 0; i < count; ++i)
    {
        add_transition(transitions[i].from, transitions[i].to);
    }
}

void StateMachine::set_initial(int32_t state_id)
{
    initial_ = state_id;
}

void StateMachine::start()
{
    std::map<int32_t, IState*>::iterator it = states_.find(initial_);
    if (it == states_.end())
    {
        printLog_E("[%s] initial state %d is not registered", name_.c_str(), initial_);
        return;
    }
    printLog_I("[%s] start in %s", name_.c_str(), it->second->name());
    current_ = nullptr;
    enter(it->second);
}

void StateMachine::shutdown()
{
    if (current_ != nullptr)
    {
        printLog_I("[%s] shutdown in %s", name_.c_str(), current_->name());
        current_->on_exit();
        current_ = nullptr;
    }
}

int32_t StateMachine::current() const
{
    return current_ != nullptr ? current_->id() : kNoState;
}

const char* StateMachine::current_name() const
{
    return current_ != nullptr ? current_->name() : "NONE";
}

void StateMachine::dispatch(const utils::EventData& event)
{
    if (current_ == nullptr)
    {
        return;
    }
    const int32_t next = current_->on_event(event);
    if (next != current_->id())
    {
        transition_to(next);
    }
}

bool StateMachine::transition_to(int32_t state_id)
{
    if (current_ == nullptr)
    {
        printLog_W("[%s] not started, transition to %d ignored", name_.c_str(), state_id);
        return false;
    }
    IState* target = allowed_target(state_id);
    if (target == nullptr)
    {
        printLog_W("[%s] invalid transition %s -> %d ignored", name_.c_str(), current_->name(), state_id);
        return false;
    }
    enter(target);
    return true;
}

IState* StateMachine::allowed_target(int32_t state_id) const
{
    std::map<int32_t, std::set<int32_t>>::const_iterator allowed = transitions_.find(current_->id());
    std::map<int32_t, IState*>::const_iterator target = states_.find(state_id);
    if (allowed == transitions_.end() || allowed->second.count(state_id) == 0 || target == states_.end())
    {
        return nullptr;
    }
    return target->second;
}

void StateMachine::enter(IState* target)
{
    for (int step = 0; step < kMaxCompletionSteps && target != nullptr; ++step)
    {
        if (current_ != nullptr)
        {
            printLog_I("[%s] %s -> %s", name_.c_str(), current_->name(), target->name());
            current_->on_exit();
        }
        current_ = target;
        current_->on_enter();
        const int32_t next = current_->completion_target();
        if (next == current_->id())
        {
            return;
        }
        target = allowed_target(next);
        if (target == nullptr)
        {
            printLog_W("[%s] invalid completion %s -> %d ignored", name_.c_str(), current_->name(), next);
            return;
        }
    }
    printLog_W("[%s] completion chain stopped in %s", name_.c_str(), current_name());
}
}
