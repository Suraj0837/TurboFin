#include "core/Kernel.hpp"
#include <stdexcept>
#include <iostream>
#include <algorithm>

namespace abides {

Kernel::Kernel(SimTime start_time, SimTime stop_time) 
    : start_time_(start_time),
      stop_time_(stop_time),
      current_time_(start_time),
      message_seq_generator_(1) {
    if (stop_time < start_time) {
        throw std::invalid_argument("Simulation stop_time cannot precede start_time.");
    }
}

void Kernel::set_stop_time(SimTime stop_time) {
    if (stop_time < current_time_) {
        throw std::invalid_argument("Simulation stop_time cannot precede current simulation time.");
    }
    stop_time_ = stop_time;
}

void Kernel::register_agent(Agent* agent) {
    if (!agent) return;
    agents_[agent->get_id()] = agent;
}

void Kernel::schedule_message(SimTime delivery_time, AgentId sender_id, AgentId recipient_id, std::unique_ptr<Message> msg) {
    if (delivery_time < current_time_) {
        throw std::runtime_error("Causality violation: Cannot schedule an event in the past.");
    }
    
    // Create event, assign simulation-local sequence ID
    Event event{delivery_time, sender_id, recipient_id, message_seq_generator_++, std::move(msg)};
    event_queue_.push_back(std::move(event));
    std::push_heap(event_queue_.begin(), event_queue_.end(), std::greater<Event>());
}

void Kernel::inject_external_event(SimTime delivery_time, AgentId sender_id, AgentId recipient_id, std::unique_ptr<Message> msg) {
    // Exact same path as internal scheduling. Thread synchronization must be handled
    // by the external adapter prior to invoking this function.
    schedule_message(delivery_time, sender_id, recipient_id, std::move(msg));
}

void Kernel::run() {
    while (!event_queue_.empty()) {
        // Peek at earliest event in min-heap
        const Event& next_event = event_queue_.front();
        if (next_event.delivery_time > stop_time_) {
            // Reached configured simulation horizon
            current_time_ = stop_time_;
            break;
        }

        // Pop heap moves the smallest element to the back of the vector
        std::pop_heap(event_queue_.begin(), event_queue_.end(), std::greater<Event>());
        Event event = std::move(event_queue_.back());
        event_queue_.pop_back();

        // Advance simulation clock
        current_time_ = event.delivery_time;

        // Dispatch message
        auto it = agents_.find(event.recipient_id);
        if (it != agents_.end()) {
            it->second->receive_message(current_time_, event.sender_id, std::move(event.message));
        }
    }
}

} // namespace abides
