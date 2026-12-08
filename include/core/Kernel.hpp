#pragma once
#include <queue>
#include <vector>
#include <unordered_map>
#include <memory>
#include <limits>
#include "core/Types.hpp"
#include "core/Event.hpp"
#include "core/Agent.hpp"

namespace abides {

class Kernel {
public:
    Kernel(SimTime start_time, SimTime stop_time = std::numeric_limits<SimTime>::max());

    // Register an agent with the Kernel
    void register_agent(Agent* agent);

    // Core event scheduling pipeline used by internal agents
    void schedule_message(SimTime delivery_time, AgentId sender_id, AgentId recipient_id, std::unique_ptr<Message> msg);

    // External injection boundary: allows app-level adapters to insert events deterministically
    void inject_external_event(SimTime delivery_time, AgentId sender_id, AgentId recipient_id, std::unique_ptr<Message> msg);

    // Run simulation until the queue is empty or the configured horizon is reached
    void run();

    SimTime get_current_time() const { return current_time_; }
    SimTime get_start_time() const { return start_time_; }
    SimTime get_stop_time() const { return stop_time_; }
    void set_stop_time(SimTime stop_time);

    size_t get_queue_size() const { return event_queue_.size(); }
    bool is_queue_empty() const { return event_queue_.empty(); }
    bool is_terminated() const { return event_queue_.empty() || event_queue_.front().delivery_time > stop_time_; }

private:
    SimTime start_time_;
    SimTime stop_time_;
    SimTime current_time_;
    MessageId message_seq_generator_;
    
    std::unordered_map<AgentId, Agent*> agents_;
    std::vector<Event> event_queue_;
};

} // namespace abides
