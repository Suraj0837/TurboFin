#pragma once
#include "core/Types.hpp"
#include "core/Message.hpp"
#include <memory>

namespace abides {

// Minimal Agent interface required by the Kernel for Phase 2 message dispatch.
// The full agent lifecycle will be fleshed out in Phase 3.
class Agent {
public:
    virtual ~Agent() = default;
    virtual AgentId get_id() const = 0;
    
    // Lifecycle Hooks
    virtual void kernel_starting(SimTime /*start_time*/) {}
    virtual void wakeup(SimTime /*current_time*/) {}
    
    // Message Dispatch
    virtual void receive_message(SimTime current_time, AgentId sender_id, std::unique_ptr<Message> msg) = 0;
};

} // namespace abides
