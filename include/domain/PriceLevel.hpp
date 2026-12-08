#pragma once
#include "domain/Order.hpp"
#include <list>

namespace abides {

struct PriceLevel {
    Price price;
    std::list<Order> visible_orders;
    std::list<Order> hidden_orders;
    
    PriceLevel(Price p) : price(p) {}
    
    Quantity total_visible_quantity() const {
        Quantity total = 0;
        for (const auto& o : visible_orders) total += o.remaining_quantity;
        return total;
    }
    
    bool is_empty() const {
        return visible_orders.empty() && hidden_orders.empty();
    }
};

} // namespace abides
