#include "core/TradingAgent.hpp"
#include <stdexcept>
#include <limits>
#include <algorithm>

namespace abides {

TradingAgent::TradingAgent(AgentId id, Kernel* kernel, std::unique_ptr<ITradingStrategy> strategy, std::unique_ptr<ILatencyModel> latency_model, uint64_t random_seed, Cash initial_cash, Quantity initial_position)
    : id_(id), kernel_(kernel), strategy_(std::move(strategy)), latency_model_(std::move(latency_model)), rng_(random_seed), cash_(initial_cash), position_(initial_position) {}

void TradingAgent::kernel_starting(SimTime /*start_time*/) {
    // Basic startup logic
}

void TradingAgent::wakeup(SimTime current_time) {
    TradingContext ctx{current_time, cash_, position_, open_orders_.size()};
    std::vector<OrderAction> actions = strategy_->on_wakeup(ctx);
    execute_actions(current_time, actions);
}

void TradingAgent::receive_message(SimTime current_time, AgentId sender_id, std::unique_ptr<Message> msg) {
    (void)sender_id;
    if (auto* m = dynamic_cast<OrderAcceptedMsg*>(msg.get())) {
        handle_order_accepted(m);
        return;
    } else if (auto* m = dynamic_cast<OrderExecutedMsg*>(msg.get())) {
        handle_order_executed(m);
        return;
    } else if (auto* m = dynamic_cast<OrderCancelledMsg*>(msg.get())) {
        handle_order_cancelled(m);
        return;
    } else if (auto* m = dynamic_cast<OrderModifiedMsg*>(msg.get())) {
        handle_order_modified(m);
        return;
    } else if (auto* m = dynamic_cast<OrderReplacedMsg*>(msg.get())) {
        handle_order_replaced(m);
        return;
    } else if (auto* m = dynamic_cast<CancelRejectedMsg*>(msg.get())) {
        handle_cancel_rejected(m);
        return;
    } else if (auto* m = dynamic_cast<ModifyRejectedMsg*>(msg.get())) {
        handle_modify_rejected(m);
        return;
    } else if (auto* m = dynamic_cast<ReplaceRejectedMsg*>(msg.get())) {
        handle_replace_rejected(m);
        return;
    } else if (auto* m = dynamic_cast<OrderRejectedMsg*>(msg.get())) {
        handle_order_rejected(m);
        return;
    } else if (auto* m = dynamic_cast<MarketClosedMsg*>(msg.get())) {
        handle_market_closed(m);
        return;
    } else if (auto* m = dynamic_cast<MarketDataResponseMsg*>(msg.get())) {
        handle_market_data_response(current_time, m);
        return;
    } else if (auto* m = dynamic_cast<MarketDataUpdateMsg*>(msg.get())) {
        handle_market_data_update(current_time, m);
        return;
    }

    // Default trigger for strategies (preserves Phase 3 & 4 tests)
    MarketObservation obs{100, 105, 10, 10, 102};
    TradingContext ctx{current_time, cash_, position_, open_orders_.size()};
    std::vector<OrderAction> actions = strategy_->on_market_data(ctx, obs);
    execute_actions(current_time, actions);
}

std::optional<TrackedOrder> TradingAgent::get_order(OrderId order_id) const {
    auto it = open_orders_.find(order_id);
    if (it != open_orders_.end()) return it->second;
    auto it_term = terminal_orders_.find(order_id);
    if (it_term != terminal_orders_.end()) return it_term->second;
    return std::nullopt;
}

bool TradingAgent::has_open_order(OrderId order_id) const {
    return open_orders_.find(order_id) != open_orders_.end();
}

std::optional<TrackedOrder> TradingAgent::get_terminal_order(OrderId order_id) const {
    auto it_term = terminal_orders_.find(order_id);
    if (it_term != terminal_orders_.end()) return it_term->second;
    return std::nullopt;
}

void TradingAgent::clear_terminal_history() {
    terminal_orders_.clear();
    terminal_order_fifo_.clear();
}

void TradingAgent::record_terminal_order(const TrackedOrder& order) {
    if (terminal_orders_.find(order.order_id) == terminal_orders_.end()) {
        if (terminal_order_fifo_.size() >= MAX_TERMINAL_HISTORY) {
            OrderId oldest_id = terminal_order_fifo_.front();
            terminal_order_fifo_.pop_front();
            terminal_orders_.erase(oldest_id);
        }
        terminal_order_fifo_.push_back(order.order_id);
    }
    terminal_orders_[order.order_id] = order;
}

void TradingAgent::handle_order_accepted(const OrderAcceptedMsg* msg) {
    if (!msg) return;
    auto it = open_orders_.find(msg->order.order_id);
    if (it == open_orders_.end()) {
        return; // Stale or unknown acceptance
    }
    if (it->second.status == OrderStatus::NEW) {
        it->second.status = OrderStatus::ACCEPTED;
        if (it->second.cumulative_executed_quantity == 0) {
            it->second.tracked_remaining_quantity = msg->order.remaining_quantity;
        }
    }
}

void TradingAgent::handle_order_executed(const OrderExecutedMsg* msg) {
    if (!msg || msg->execution_price <= 0 || msg->execution_quantity <= 0) {
        return;
    }
    auto it = open_orders_.find(msg->order_id);
    if (it == open_orders_.end()) {
        return; // Stale or unknown execution
    }
    TrackedOrder& order = it->second;
    if (msg->execution_quantity > order.tracked_remaining_quantity) {
        return; // Defensive check: invalid fill quantity exceeding tracked remaining
    }

    // Phase 7B Portfolio Accounting: compute exact notional and update cash & position
    if (msg->execution_quantity > std::numeric_limits<Cash>::max() / msg->execution_price) {
        throw std::overflow_error("Execution notional overflow");
    }
    Cash notional = static_cast<Cash>(msg->execution_price) * msg->execution_quantity;

    if (order.side == Side::BID) {
        // Buy: debit cash, credit position
        if (cash_ < std::numeric_limits<Cash>::min() + notional) throw std::overflow_error("Cash underflow");
        if (position_ > std::numeric_limits<Quantity>::max() - msg->execution_quantity) throw std::overflow_error("Position overflow");
        cash_ -= notional;
        position_ += msg->execution_quantity;
    } else {
        // Sell: credit cash, debit position
        if (cash_ > std::numeric_limits<Cash>::max() - notional) throw std::overflow_error("Cash overflow");
        if (position_ < std::numeric_limits<Quantity>::min() + msg->execution_quantity) throw std::overflow_error("Position underflow");
        cash_ += notional;
        position_ -= msg->execution_quantity;
    }

    order.tracked_remaining_quantity -= msg->execution_quantity;
    order.cumulative_executed_quantity += msg->execution_quantity;

    if (order.tracked_remaining_quantity == 0) {
        order.status = OrderStatus::FILLED;
        // Clean up pending mutations for this filled order
        pending_cancellations_.erase(order.order_id);
        pending_modifications_.erase(order.order_id);
        for (auto it_rep = pending_replacements_.begin(); it_rep != pending_replacements_.end(); ) {
            if (it_rep->second.old_order_id == order.order_id) {
                it_rep = pending_replacements_.erase(it_rep);
            } else {
                ++it_rep;
            }
        }
        record_terminal_order(order);
        open_orders_.erase(it);
    } else {
        order.status = OrderStatus::PARTIALLY_FILLED;
    }
}

void TradingAgent::handle_order_cancelled(const OrderCancelledMsg* msg) {
    if (!msg) return;
    auto it_pending = pending_cancellations_.find(msg->order_id);
    if (it_pending != pending_cancellations_.end()) {
        // Request generated by TradingAgent: require exact match!
        if (it_pending->second != msg->request_id) {
            return; // Zero or mismatched request_id cannot resolve a nonzero pending request
        }
        pending_cancellations_.erase(it_pending);
    } else {
        // No pending request: backward-compatible / unsolicited cancel only allowed if request_id == 0
        if (msg->request_id != 0) {
            return;
        }
    }
    auto it = open_orders_.find(msg->order_id);
    if (it == open_orders_.end()) {
        return; // Stale or duplicate cancellation
    }
    TrackedOrder order = it->second;
    order.status = OrderStatus::CANCELED;
    order.is_pending_cancel = false;
    record_terminal_order(order);
    open_orders_.erase(it);
}

void TradingAgent::handle_cancel_rejected(const CancelRejectedMsg* msg) {
    if (!msg) return;
    auto it_pending = pending_cancellations_.find(msg->order_id);
    if (it_pending == pending_cancellations_.end()) {
        return; // Stale or duplicate rejection
    }
    if (it_pending->second != msg->request_id) {
        return; // Exact match required
    }
    pending_cancellations_.erase(it_pending);
    auto it = open_orders_.find(msg->order_id);
    if (it != open_orders_.end()) {
        it->second.is_pending_cancel = false;
    }
}

void TradingAgent::handle_order_modified(const OrderModifiedMsg* msg) {
    if (!msg || msg->new_quantity <= 0) return;
    auto it_pending = pending_modifications_.find(msg->order_id);
    if (it_pending != pending_modifications_.end()) {
        // Request generated by TradingAgent: require exact match!
        if (it_pending->second.request_id != msg->request_id) {
            return; // Zero or mismatched request_id cannot resolve nonzero pending request
        }
        pending_modifications_.erase(it_pending);
    } else {
        // Isolated backward-compatibility: only zero-ID allowed when no pending request
        if (msg->request_id != 0) {
            return;
        }
    }
    auto it = open_orders_.find(msg->order_id);
    if (it == open_orders_.end()) {
        return; // Stale modification
    }
    TrackedOrder& order = it->second;
    order.tracked_remaining_quantity = msg->new_quantity;
    order.is_pending_modify = false;
    if (order.status == OrderStatus::NEW) {
        order.status = OrderStatus::ACCEPTED;
    }
}

void TradingAgent::handle_modify_rejected(const ModifyRejectedMsg* msg) {
    if (!msg) return;
    auto it_pending = pending_modifications_.find(msg->order_id);
    if (it_pending == pending_modifications_.end()) {
        return;
    }
    if (it_pending->second.request_id != msg->request_id) {
        return;
    }
    pending_modifications_.erase(it_pending);
    auto it = open_orders_.find(msg->order_id);
    if (it != open_orders_.end()) {
        it->second.is_pending_modify = false;
    }
}

void TradingAgent::handle_order_replaced(const OrderReplacedMsg* msg) {
    if (!msg) return;
    auto it_pending = pending_replacements_.find(msg->new_order_id);
    if (it_pending == pending_replacements_.end()) {
        return; // Stale, duplicate, or unprompted replacement
    }
    if (msg->old_order_id != it_pending->second.old_order_id) {
        return; // Mismatched parent ID
    }
    if (it_pending->second.request_id != msg->request_id) {
        return; // Exact match required
    }
    PendingReplacement pending = it_pending->second;
    pending_replacements_.erase(it_pending);

    auto it_old = open_orders_.find(pending.old_order_id);
    if (it_old != open_orders_.end()) {
        TrackedOrder old_order = it_old->second;
        old_order.status = OrderStatus::CANCELED;
        old_order.is_pending_replace = false;
        record_terminal_order(old_order);
        open_orders_.erase(it_old);
    }

    open_orders_.emplace(pending.new_order_id, TrackedOrder{
        pending.new_order_id,
        OrderType::LIMIT,
        pending.side,
        pending.new_price,
        pending.new_quantity,
        pending.new_quantity,
        0,
        OrderStatus::NEW,
        false, false, false
    });
}

void TradingAgent::handle_replace_rejected(const ReplaceRejectedMsg* msg) {
    if (!msg) return;
    auto it_pending = pending_replacements_.find(msg->new_order_id);
    if (it_pending == pending_replacements_.end()) {
        return; // Stale or duplicate
    }
    if (msg->old_order_id != it_pending->second.old_order_id) {
        return; // Mismatched parent ID
    }
    if (it_pending->second.request_id != msg->request_id) {
        return; // Mismatched request ID
    }
    PendingReplacement pending = it_pending->second;
    pending_replacements_.erase(it_pending);

    auto it_old = open_orders_.find(pending.old_order_id);
    if (it_old != open_orders_.end()) {
        it_old->second.is_pending_replace = false;
    }
}

void TradingAgent::handle_order_rejected(const OrderRejectedMsg* msg) {
    if (!msg) return;
    auto it = open_orders_.find(msg->order_id);
    if (it == open_orders_.end()) {
        return; // Stale or unknown rejection
    }
    TrackedOrder rejected_order = it->second;
    rejected_order.status = OrderStatus::REJECTED;
    record_terminal_order(rejected_order);
    open_orders_.erase(it);
}

void TradingAgent::handle_market_closed(const MarketClosedMsg* /*msg*/) {
    mkt_closed_ = true;
}

void TradingAgent::handle_market_data_response(SimTime current_time, const MarketDataResponseMsg* msg) {
    if (!msg) return;
    auto it = pending_queries_.find(msg->request_id);
    if (it == pending_queries_.end()) {
        return; // Unknown, duplicate, or stale query response: safely ignore per convention
    }
    pending_queries_.erase(it);
    last_market_data_request_id_ = msg->request_id;

    // Freshness check: incoming snapshot must be strictly newer in timestamp,
    // or if equal in timestamp, it must have sequence_number >= current sequence_number.
    bool is_fresher = !last_market_data_.has_value() ||
                      (msg->snapshot.timestamp > last_market_data_->timestamp) ||
                      (msg->snapshot.timestamp == last_market_data_->timestamp &&
                       msg->snapshot.sequence_number >= last_market_data_->sequence_number);

    if (is_fresher) {
        last_market_data_ = msg->snapshot;

        if (strategy_) {
            Price b_bid = msg->snapshot.best_bid ? msg->snapshot.best_bid->price : 0;
            Price b_ask = msg->snapshot.best_ask ? msg->snapshot.best_ask->price : 0;
            Quantity b_vol = msg->snapshot.best_bid ? msg->snapshot.best_bid->quantity : 0;
            Quantity a_vol = msg->snapshot.best_ask ? msg->snapshot.best_ask->quantity : 0;
            Price last_trade = msg->snapshot.last_trade_price;
            MarketObservation obs{b_bid, b_ask, b_vol, a_vol, last_trade};
            TradingContext ctx{current_time, cash_, position_, open_orders_.size()};
            std::vector<OrderAction> actions = strategy_->on_market_data(ctx, obs);
            execute_actions(current_time, actions);
        }
    }
}

void TradingAgent::handle_market_data_update(SimTime current_time, const MarketDataUpdateMsg* msg) {
    if (!msg) return;
    bool is_fresher = !last_market_data_.has_value() ||
                      (msg->snapshot.timestamp > last_market_data_->timestamp) ||
                      (msg->snapshot.timestamp == last_market_data_->timestamp &&
                       msg->snapshot.sequence_number >= last_market_data_->sequence_number);

    if (is_fresher) {
        last_market_data_ = msg->snapshot;

        if (strategy_) {
            Price b_bid = msg->snapshot.best_bid ? msg->snapshot.best_bid->price : 0;
            Price b_ask = msg->snapshot.best_ask ? msg->snapshot.best_ask->price : 0;
            Quantity b_vol = msg->snapshot.best_bid ? msg->snapshot.best_bid->quantity : 0;
            Quantity a_vol = msg->snapshot.best_ask ? msg->snapshot.best_ask->quantity : 0;
            Price last_trade = msg->snapshot.last_trade_price;
            MarketObservation obs{b_bid, b_ask, b_vol, a_vol, last_trade};
            TradingContext ctx{current_time, cash_, position_, open_orders_.size()};
            std::vector<OrderAction> actions = strategy_->on_market_data(ctx, obs);
            execute_actions(current_time, actions);
        }
    }
}

void TradingAgent::query_market_data(SimTime current_time, uint32_t depth, RequestId request_id, AgentId exchange_id) {
    SimTime latency = latency_model_ ? latency_model_->get_latency(rng_) : 0;
    if (std::numeric_limits<SimTime>::max() - current_time < latency) throw std::overflow_error("SimTime overflow computing delivery time");
    if (request_id == 0) {
        if (local_request_id_counter_ == std::numeric_limits<uint32_t>::max()) throw std::overflow_error("RequestId counter overflow");
        request_id = (static_cast<uint64_t>(id_) << 32) | (++local_request_id_counter_);
    } else {
        if (pending_queries_.find(request_id) != pending_queries_.end()) {
            return; // Request ID already pending: drop duplicate submission
        }
    }
    pending_queries_.insert(request_id);
    kernel_->schedule_message(current_time + latency, id_, exchange_id, std::make_unique<MarketDataQueryMsg>(request_id, depth));
}

void TradingAgent::subscribe_market_data(SimTime current_time, SubscriptionType sub_type, uint32_t depth, AgentId exchange_id) {
    SimTime latency = latency_model_ ? latency_model_->get_latency(rng_) : 0;
    if (std::numeric_limits<SimTime>::max() - current_time < latency) throw std::overflow_error("SimTime overflow computing delivery time");
    kernel_->schedule_message(current_time + latency, id_, exchange_id, std::make_unique<MarketDataSubscribeMsg>(sub_type, depth));
}

void TradingAgent::unsubscribe_market_data(SimTime current_time, AgentId exchange_id) {
    SimTime latency = latency_model_ ? latency_model_->get_latency(rng_) : 0;
    if (std::numeric_limits<SimTime>::max() - current_time < latency) throw std::overflow_error("SimTime overflow computing delivery time");
    kernel_->schedule_message(current_time + latency, id_, exchange_id, std::make_unique<MarketDataUnsubscribeMsg>());
}

void TradingAgent::execute_actions(SimTime current_time, const std::vector<OrderAction>& actions) {
    for (const auto& action : actions) {
        if (action.type == ActionType::SUBMIT) {
            if (action.quantity <= 0 || action.price < 0) continue; // Allow price 0 for MARKET, drop negative.
            OrderType type = (action.price == 0) ? OrderType::MARKET : OrderType::LIMIT;
            
            SimTime latency = latency_model_->get_latency(rng_);
            if (std::numeric_limits<SimTime>::max() - current_time < latency) throw std::overflow_error("SimTime overflow computing delivery time");
            if (local_order_id_counter_ == std::numeric_limits<uint32_t>::max()) throw std::overflow_error("OrderId counter overflow");
            
            OrderId new_id = (static_cast<uint64_t>(id_) << 32) | (++local_order_id_counter_);
            open_orders_.emplace(new_id, TrackedOrder{
                new_id, type, action.side, action.price, action.quantity, action.quantity, 0, OrderStatus::NEW, false, false, false
            });
            kernel_->schedule_message(current_time + latency, id_, 0, std::make_unique<OrderMsg>(new_id, type, action.side, action.price, action.quantity));
        } else if (action.type == ActionType::CANCEL) {
            if (action.target_order_id == 0) {
                // Cancel all currently open orders (convenience for MarketMaker and multi-order strategies)
                std::vector<OrderId> to_cancel;
                to_cancel.reserve(open_orders_.size());
                for (const auto& [oid, order] : open_orders_) {
                    if (!order.is_pending_cancel && !order.is_pending_replace && !order.is_pending_modify) {
                        to_cancel.push_back(oid);
                    }
                }
                for (OrderId oid : to_cancel) {
                    open_orders_[oid].is_pending_cancel = true;
                    SimTime latency = latency_model_->get_latency(rng_);
                    if (std::numeric_limits<SimTime>::max() - current_time < latency) throw std::overflow_error("SimTime overflow computing delivery time");
                    if (local_request_id_counter_ == std::numeric_limits<uint32_t>::max()) throw std::overflow_error("RequestId counter overflow");
                    RequestId req_id = (static_cast<uint64_t>(id_) << 32) | (++local_request_id_counter_);
                    pending_cancellations_.emplace(oid, req_id);
                    kernel_->schedule_message(current_time + latency, id_, 0, std::make_unique<CancelMsg>(oid, req_id));
                }
                continue;
            }
            auto it = open_orders_.find(action.target_order_id);
            if (it != open_orders_.end()) {
                if (it->second.is_pending_cancel || it->second.is_pending_replace || it->second.is_pending_modify) {
                    continue; // Single pending mutation limit
                }
                it->second.is_pending_cancel = true;
            }
            
            SimTime latency = latency_model_->get_latency(rng_);
            if (std::numeric_limits<SimTime>::max() - current_time < latency) throw std::overflow_error("SimTime overflow computing delivery time");
            if (local_request_id_counter_ == std::numeric_limits<uint32_t>::max()) throw std::overflow_error("RequestId counter overflow");
            RequestId req_id = (static_cast<uint64_t>(id_) << 32) | (++local_request_id_counter_);
            
            pending_cancellations_.emplace(action.target_order_id, req_id);
            kernel_->schedule_message(current_time + latency, id_, 0, std::make_unique<CancelMsg>(action.target_order_id, req_id));
        } else if (action.type == ActionType::MODIFY) {
            if (action.target_order_id <= 0 || action.quantity <= 0) continue;
            auto it = open_orders_.find(action.target_order_id);
            if (it == open_orders_.end()) {
                continue; // Cannot modify or replace an untracked order
            }
            if (it->second.is_pending_cancel || it->second.is_pending_replace || it->second.is_pending_modify) {
                continue; // Single pending mutation limit
            }
            if (action.price > 0) {
                it->second.is_pending_replace = true;
            } else {
                it->second.is_pending_modify = true;
            }
            
            SimTime latency = latency_model_->get_latency(rng_);
            if (std::numeric_limits<SimTime>::max() - current_time < latency) throw std::overflow_error("SimTime overflow computing delivery time");
            if (local_request_id_counter_ == std::numeric_limits<uint32_t>::max()) throw std::overflow_error("RequestId counter overflow");
            RequestId req_id = (static_cast<uint64_t>(id_) << 32) | (++local_request_id_counter_);
            
            if (action.price > 0) {
                if (local_order_id_counter_ == std::numeric_limits<uint32_t>::max()) throw std::overflow_error("OrderId counter overflow");
                OrderId new_id = (static_cast<uint64_t>(id_) << 32) | (++local_order_id_counter_);
                pending_replacements_.emplace(new_id, PendingReplacement{action.target_order_id, new_id, req_id, action.side, action.price, action.quantity});
                kernel_->schedule_message(current_time + latency, id_, 0, std::make_unique<ReplaceMsg>(action.target_order_id, new_id, action.side, action.price, action.quantity, req_id));
            } else {
                pending_modifications_.emplace(action.target_order_id, PendingModification{action.target_order_id, req_id, action.quantity});
                kernel_->schedule_message(current_time + latency, id_, 0, std::make_unique<ModifyMsg>(action.target_order_id, action.quantity, req_id));
            }
        }
    }
}

} // namespace abides
