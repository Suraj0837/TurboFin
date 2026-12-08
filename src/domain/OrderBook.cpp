#include "domain/OrderBook.hpp"
#include <stdexcept>
#include <algorithm>

namespace abides {

void OrderBook::clean_empty_levels(Side side, Price price1, Price price2) {
    if (side == Side::BID) {
        if (bids_.count(price1) && bids_.at(price1).is_empty()) bids_.erase(price1);
        if (price2 != price1 && bids_.count(price2) && bids_.at(price2).is_empty()) bids_.erase(price2);
    } else {
        if (asks_.count(price1) && asks_.at(price1).is_empty()) asks_.erase(price1);
        if (price2 != price1 && asks_.count(price2) && asks_.at(price2).is_empty()) asks_.erase(price2);
    }
}

void OrderBook::enter_ptc_order(Order order) {
    Order hidden_order = order;
    Order visible_order = order;
    
    hidden_order.is_hidden = true;
    hidden_order.limit_price += (order.side == Side::BID) ? 1 : -1;
    hidden_order.status = OrderStatus::ACCEPTED;
    
    visible_order.is_hidden = false;
    visible_order.status = OrderStatus::ACCEPTED;
    
    OrderLocation loc;
    loc.side = order.side;
    loc.has_primary = true;
    loc.primary_is_hidden = true;
    loc.primary_price = hidden_order.limit_price;
    
    loc.has_secondary = true;
    loc.secondary_is_hidden = false;
    loc.secondary_price = visible_order.limit_price;
    
    if (order.side == Side::BID) {
        bids_.try_emplace(loc.primary_price, loc.primary_price);
        bids_.at(loc.primary_price).hidden_orders.push_back(hidden_order);
        loc.primary_iterator = std::prev(bids_.at(loc.primary_price).hidden_orders.end());
        
        bids_.try_emplace(loc.secondary_price, loc.secondary_price);
        bids_.at(loc.secondary_price).visible_orders.push_back(visible_order);
        loc.secondary_iterator = std::prev(bids_.at(loc.secondary_price).visible_orders.end());
    } else {
        asks_.try_emplace(loc.primary_price, loc.primary_price);
        asks_.at(loc.primary_price).hidden_orders.push_back(hidden_order);
        loc.primary_iterator = std::prev(asks_.at(loc.primary_price).hidden_orders.end());
        
        asks_.try_emplace(loc.secondary_price, loc.secondary_price);
        asks_.at(loc.secondary_price).visible_orders.push_back(visible_order);
        loc.secondary_iterator = std::prev(asks_.at(loc.secondary_price).visible_orders.end());
    }
    
    order_index_[order.order_id] = loc;
}

void OrderBook::enter_order(Order order) {
    if (order.is_price_to_comply) {
        enter_ptc_order(order);
        return;
    }
    
    order.status = OrderStatus::ACCEPTED;
    
    OrderLocation loc;
    loc.side = order.side;
    loc.has_primary = true;
    loc.primary_price = order.limit_price;
    loc.primary_is_hidden = order.is_hidden;
    loc.has_secondary = false;
    
    if (order.side == Side::BID) {
        bids_.try_emplace(order.limit_price, order.limit_price);
        if (order.is_hidden) {
            bids_.at(order.limit_price).hidden_orders.push_back(order);
            loc.primary_iterator = std::prev(bids_.at(order.limit_price).hidden_orders.end());
        } else {
            bids_.at(order.limit_price).visible_orders.push_back(order);
            loc.primary_iterator = std::prev(bids_.at(order.limit_price).visible_orders.end());
        }
    } else {
        asks_.try_emplace(order.limit_price, order.limit_price);
        if (order.is_hidden) {
            asks_.at(order.limit_price).hidden_orders.push_back(order);
            loc.primary_iterator = std::prev(asks_.at(order.limit_price).hidden_orders.end());
        } else {
            asks_.at(order.limit_price).visible_orders.push_back(order);
            loc.primary_iterator = std::prev(asks_.at(order.limit_price).visible_orders.end());
        }
    }
    
    order_index_[order.order_id] = loc;
}

std::vector<MatchResult> OrderBook::execute_order(Order& order) {
    std::vector<MatchResult> results;
    
    while (order.remaining_quantity > 0) {
        bool is_bid = (order.side == Side::BID);
        
        if (is_bid) {
            if (asks_.empty()) break;
            auto it = asks_.begin();
            if (order.type == OrderType::LIMIT && it->first > order.limit_price) break;
            
            PriceLevel& level = it->second;
            std::list<Order>* active_list = nullptr;
            
            if (!level.visible_orders.empty()) {
                active_list = &level.visible_orders;
            } else if (!level.hidden_orders.empty()) {
                active_list = &level.hidden_orders;
            } else {
                asks_.erase(it);
                continue;
            }
            
            Order& resting = active_list->front();
            
            if (resting.is_price_to_comply && !resting.is_hidden) {
                throw std::runtime_error("Should not be executing on the visible half of a price to comply order!");
            }
            
            Quantity fill_qty = std::min(order.remaining_quantity, resting.remaining_quantity);
            Price fill_price = resting.limit_price;
            
            results.push_back({resting.order_id, resting.agent_id, order.order_id, order.agent_id, fill_price, fill_qty});
            
            order.remaining_quantity -= fill_qty;
            resting.remaining_quantity -= fill_qty;
            resting.status = (resting.remaining_quantity == 0) ? OrderStatus::FILLED : OrderStatus::PARTIALLY_FILLED;
            
            if (resting.is_price_to_comply && order_index_.count(resting.order_id)) {
                OrderLocation& loc = order_index_[resting.order_id];
                if (loc.has_secondary) {
                    loc.secondary_iterator->remaining_quantity -= fill_qty;
                    loc.secondary_iterator->status = resting.status;
                }
            }
            
            if (resting.remaining_quantity == 0) {
                OrderId resting_id = resting.order_id;
                OrderLocation loc = order_index_[resting_id];
                
                if (loc.has_secondary) {
                    asks_.at(loc.secondary_price).visible_orders.erase(loc.secondary_iterator);
                    if (asks_.at(loc.secondary_price).is_empty()) asks_.erase(loc.secondary_price);
                }
                
                active_list->erase(loc.primary_iterator);
                if (level.is_empty()) asks_.erase(it);
                
                order_index_.erase(resting_id);
            }
            
        } else { // ASK
            if (bids_.empty()) break;
            auto it = bids_.begin();
            if (order.type == OrderType::LIMIT && it->first < order.limit_price) break;
            
            PriceLevel& level = it->second;
            std::list<Order>* active_list = nullptr;
            
            if (!level.visible_orders.empty()) {
                active_list = &level.visible_orders;
            } else if (!level.hidden_orders.empty()) {
                active_list = &level.hidden_orders;
            } else {
                bids_.erase(it);
                continue;
            }
            
            Order& resting = active_list->front();
            
            if (resting.is_price_to_comply && !resting.is_hidden) {
                throw std::runtime_error("Should not be executing on the visible half of a price to comply order!");
            }
            
            Quantity fill_qty = std::min(order.remaining_quantity, resting.remaining_quantity);
            Price fill_price = resting.limit_price;
            
            results.push_back({resting.order_id, resting.agent_id, order.order_id, order.agent_id, fill_price, fill_qty});
            
            order.remaining_quantity -= fill_qty;
            resting.remaining_quantity -= fill_qty;
            resting.status = (resting.remaining_quantity == 0) ? OrderStatus::FILLED : OrderStatus::PARTIALLY_FILLED;
            
            if (resting.is_price_to_comply && order_index_.count(resting.order_id)) {
                OrderLocation& loc = order_index_[resting.order_id];
                if (loc.has_secondary) {
                    loc.secondary_iterator->remaining_quantity -= fill_qty;
                    loc.secondary_iterator->status = resting.status;
                }
            }
            
            if (resting.remaining_quantity == 0) {
                OrderId resting_id = resting.order_id;
                OrderLocation loc = order_index_[resting_id];
                
                if (loc.has_secondary) {
                    bids_.at(loc.secondary_price).visible_orders.erase(loc.secondary_iterator);
                    if (bids_.at(loc.secondary_price).is_empty()) bids_.erase(loc.secondary_price);
                }
                
                active_list->erase(loc.primary_iterator);
                if (level.is_empty()) bids_.erase(it);
                
                order_index_.erase(resting_id);
            }
        }
    }
    
    if (order.remaining_quantity == order.initial_quantity) {
        order.status = OrderStatus::ACCEPTED;
    } else if (order.remaining_quantity > 0) {
        order.status = OrderStatus::PARTIALLY_FILLED;
    } else {
        order.status = OrderStatus::FILLED;
    }
    
    return results;
}

std::vector<MatchResult> OrderBook::handle_limit_order(Order order) {
    if (order.remaining_quantity <= 0) return {};
    
    std::vector<MatchResult> results = execute_order(order);
    
    if (order.remaining_quantity > 0) {
        enter_order(order);
    }
    return results;
}

std::vector<MatchResult> OrderBook::handle_market_order(Order order) {
    if (order.remaining_quantity <= 0) return {};
    
    return execute_order(order);
}

bool OrderBook::cancel_order(OrderId order_id) {
    auto it = order_index_.find(order_id);
    if (it == order_index_.end()) return false;
    
    OrderLocation loc = it->second;
    order_index_.erase(it);
    
    if (loc.side == Side::BID) {
        if (loc.has_primary) {
            auto& level = bids_.at(loc.primary_price);
            if (loc.primary_is_hidden) level.hidden_orders.erase(loc.primary_iterator);
            else level.visible_orders.erase(loc.primary_iterator);
        }
        if (loc.has_secondary) {
            auto& level = bids_.at(loc.secondary_price);
            if (loc.secondary_is_hidden) level.hidden_orders.erase(loc.secondary_iterator);
            else level.visible_orders.erase(loc.secondary_iterator);
        }
    } else {
        if (loc.has_primary) {
            auto& level = asks_.at(loc.primary_price);
            if (loc.primary_is_hidden) level.hidden_orders.erase(loc.primary_iterator);
            else level.visible_orders.erase(loc.primary_iterator);
        }
        if (loc.has_secondary) {
            auto& level = asks_.at(loc.secondary_price);
            if (loc.secondary_is_hidden) level.hidden_orders.erase(loc.secondary_iterator);
            else level.visible_orders.erase(loc.secondary_iterator);
        }
    }
    
    clean_empty_levels(loc.side, loc.primary_price, loc.secondary_price);
    return true;
}

bool OrderBook::modify_order_quantity(OrderId order_id, Quantity new_quantity) {
    auto it = order_index_.find(order_id);
    if (it == order_index_.end()) return false;
    if (new_quantity <= 0) return cancel_order(order_id);
    
    OrderLocation loc = it->second;
    Quantity old_qty = loc.primary_iterator->remaining_quantity;
    
    if (new_quantity <= old_qty) {
        loc.primary_iterator->remaining_quantity = new_quantity;
        if (loc.has_secondary) loc.secondary_iterator->remaining_quantity = new_quantity;
    } else {
        loc.primary_iterator->remaining_quantity = new_quantity;
        auto& primary_list = (loc.side == Side::BID) ? 
            (loc.primary_is_hidden ? bids_.at(loc.primary_price).hidden_orders : bids_.at(loc.primary_price).visible_orders) :
            (loc.primary_is_hidden ? asks_.at(loc.primary_price).hidden_orders : asks_.at(loc.primary_price).visible_orders);
        
        primary_list.splice(primary_list.end(), primary_list, loc.primary_iterator);

        if (loc.has_secondary) {
            loc.secondary_iterator->remaining_quantity = new_quantity;
            auto& secondary_list = (loc.side == Side::BID) ? 
                (loc.secondary_is_hidden ? bids_.at(loc.secondary_price).hidden_orders : bids_.at(loc.secondary_price).visible_orders) :
                (loc.secondary_is_hidden ? asks_.at(loc.secondary_price).hidden_orders : asks_.at(loc.secondary_price).visible_orders);
            
            secondary_list.splice(secondary_list.end(), secondary_list, loc.secondary_iterator);
        }
    }
    
    return true;
}

std::optional<std::vector<MatchResult>> OrderBook::replace_order(OrderId old_order_id, Order new_order) {
    if (!cancel_order(old_order_id)) return std::nullopt;
    return handle_limit_order(new_order);
}

std::optional<std::pair<Price, Quantity>> OrderBook::get_best_bid() const {
    for (auto it = bids_.begin(); it != bids_.end(); ++it) {
        Quantity total_q = 0;
        for (const auto& o : it->second.visible_orders) total_q += o.remaining_quantity;
        if (total_q > 0) return std::make_pair(it->first, total_q);
    }
    return std::nullopt;
}

std::optional<std::pair<Price, Quantity>> OrderBook::get_best_ask() const {
    for (auto it = asks_.begin(); it != asks_.end(); ++it) {
        Quantity total_q = 0;
        for (const auto& o : it->second.visible_orders) total_q += o.remaining_quantity;
        if (total_q > 0) return std::make_pair(it->first, total_q);
    }
    return std::nullopt;
}

std::vector<std::pair<Price, Quantity>> OrderBook::get_bid_depth(size_t depth) const {
    std::vector<std::pair<Price, Quantity>> result;
    for (auto it = bids_.begin(); it != bids_.end(); ++it) {
        if (depth > 0 && result.size() >= depth) break;
        Quantity total_q = 0;
        for (const auto& o : it->second.visible_orders) total_q += o.remaining_quantity;
        if (total_q > 0) {
            result.emplace_back(it->first, total_q);
        }
    }
    return result;
}

std::vector<std::pair<Price, Quantity>> OrderBook::get_ask_depth(size_t depth) const {
    std::vector<std::pair<Price, Quantity>> result;
    for (auto it = asks_.begin(); it != asks_.end(); ++it) {
        if (depth > 0 && result.size() >= depth) break;
        Quantity total_q = 0;
        for (const auto& o : it->second.visible_orders) total_q += o.remaining_quantity;
        if (total_q > 0) {
            result.emplace_back(it->first, total_q);
        }
    }
    return result;
}

} // namespace abides
