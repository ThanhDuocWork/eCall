#ifndef STATE_MACHINE_H
#define STATE_MACHINE_H
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>

#include "IState.h"

namespace emergency_call
{
struct Transition
{
    int32_t from;
    int32_t to;
};

class StateMachine
{
public:
    // Create an empty machine named for logs
    explicit StateMachine(const std::string& name);
    // Register a state owned by the caller
    void add_state(IState* state);
    // Allow a transition from one state id to another
    void add_transition(int32_t from, int32_t to);
    // Allow every transition of a table of count entries
    void add_transitions(const Transition* transitions, size_t count);
    // Choose the state entered by start()
    void set_initial(int32_t state_id);
    // Enter the initial state
    void start();
    // Exit the current state and stop dispatching
    void shutdown();
    // Give an event to the current state and apply the transition it returns
    void dispatch(const utils::EventData& event);
    // Move to state_id when the transition table allows it, false otherwise
    bool transition_to(int32_t state_id);
    // Return the current state id, or -1 before start()
    int32_t current() const;
    // Return the current state name
    const char* current_name() const;

private:
    // Return the registered state state_id when the current state may move to it, nullptr otherwise
    IState* allowed_target(int32_t state_id) const;
    // Exit the current state, enter the target and follow completion targets
    void enter(IState* target);

    std::string name_;
    std::map<int32_t, IState*> states_;
    std::map<int32_t, std::set<int32_t>> transitions_;
    int32_t initial_;
    IState* current_;
};
}

#endif
