#pragma once
#include <memory>
#include <tuple>
#include "core/Types.hpp"
#include "core/Message.hpp"

namespace abides {

struct Event {
    SimTime delivery_time;
    AgentId sender_id;
    AgentId recipient_id;
    MessageId message_id;
    std::unique_ptr<Message> message;

    // To use std::priority_queue as a min-heap (earliest event first),
    // we define operator> so std::greater<Event> orders it correctly.
    // Python's ordering is (delivery_time, sender_id, recipient_id, message_id).
    bool operator>(const Event& other) const {
        if (delivery_time != other.delivery_time) return delivery_time > other.delivery_time;
        if (sender_id != other.sender_id) return sender_id > other.sender_id;
        if (recipient_id != other.recipient_id) return recipient_id > other.recipient_id;
        return message_id > other.message_id;
    }
};

} // namespace abides
