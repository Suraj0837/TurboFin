#pragma once
#include "domain/PriceLevel.hpp"
#include <map>
#include <unordered_map>
#include <vector>
#include <optional>

namespace abides {

struct MatchResult {
    OrderId resting_order_id;
    AgentId resting_agent_id;
    OrderId incoming_order_id;
    AgentId incoming_agent_id;
    Price execution_price;
    Quantity execution_quantity;
};

struct OrderLocation {
    Side side;
    
    Price primary_price;
    std::list<Order>::iterator primary_iterator;
    bool has_primary;
    bool primary_is_hidden;
    
    Price secondary_price;
    std::list<Order>::iterator secondary_iterator;
    bool has_secondary;
    bool secondary_is_hidden;

    OrderLocation() : side(Side::BID), primary_price(0), has_primary(false), primary_is_hidden(false), secondary_price(0), has_secondary(false), secondary_is_hidden(false) {}
};

class OrderBook {
public:
    // Main processing entrypoints
    std::vector<MatchResult> handle_limit_order(Order order);
    std::vector<MatchResult> handle_market_order(Order order);
    
    // Modification operations
    bool cancel_order(OrderId order_id);
    bool modify_order_quantity(OrderId order_id, Quantity new_quantity);
    std::optional<std::vector<MatchResult>> replace_order(OrderId old_order_id, Order new_order);
    
    // Observers
    std::optional<std::pair<Price, Quantity>> get_best_bid() const;
    std::optional<std::pair<Price, Quantity>> get_best_ask() const;
    std::vector<std::pair<Price, Quantity>> get_bid_depth(size_t depth = 0) const;
    std::vector<std::pair<Price, Quantity>> get_ask_depth(size_t depth = 0) const;
    
private:
    std::map<Price, PriceLevel, std::greater<Price>> bids_;
    std::map<Price, PriceLevel, std::less<Price>> asks_;
    std::unordered_map<OrderId, OrderLocation> order_index_;
    
    void enter_order(Order order);
    void enter_ptc_order(Order order);
    std::vector<MatchResult> execute_order(Order& order);
    void clean_empty_levels(Side side, Price price1, Price price2);
};

} // namespace abides
