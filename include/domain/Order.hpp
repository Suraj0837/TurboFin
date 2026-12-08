#pragma once
#include "core/Types.hpp"
#include "core/Domain.hpp" // For Side

namespace abides {

enum class OrderType {
    LIMIT,
    MARKET
};

enum class OrderStatus {
    NEW,
    ACCEPTED,
    PARTIALLY_FILLED,
    FILLED,
    CANCELED,
    REJECTED
};

struct Order {
    OrderId order_id;
    AgentId agent_id;
    OrderType type;
    Side side;
    Price limit_price;
    Quantity initial_quantity;
    Quantity remaining_quantity;
    OrderStatus status;
    SimTime time_placed;
    
    bool is_hidden;
    bool is_price_to_comply;
    bool is_post_only;
    
    OrderId linked_order_id;

    Order(OrderId oid, AgentId aid, OrderType t, Side s, Price p, Quantity q, SimTime time, bool hidden = false, bool ptc = false, bool post_only = false)
        : order_id(oid), agent_id(aid), type(t), side(s), limit_price(p), initial_quantity(q), remaining_quantity(q),
          status(OrderStatus::NEW), time_placed(time), is_hidden(hidden), is_price_to_comply(ptc), is_post_only(post_only), linked_order_id(0) {}
};

} // namespace abides
