#pragma once
#include <memory>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <optional>
#include <deque>
#include "core/Agent.hpp"
#include "core/Kernel.hpp"
#include "core/ITradingStrategy.hpp"
#include "core/ILatencyModel.hpp"
#include "core/RNG.hpp"
#include "domain/Order.hpp"
#include "core/Message.hpp"

namespace abides {

struct TrackedOrder {
    OrderId order_id = 0;
    OrderType type = OrderType::LIMIT;
    Side side = Side::BID;
    Price limit_price = 0;
    Quantity initial_quantity = 0;
    Quantity tracked_remaining_quantity = 0;
    Quantity cumulative_executed_quantity = 0;
    OrderStatus status = OrderStatus::NEW;
    bool is_pending_cancel = false;
    bool is_pending_replace = false;
    bool is_pending_modify = false;
};

struct PendingModification {
    OrderId target_order_id = 0;
    RequestId request_id = 0;
    Quantity new_quantity = 0;
};

struct PendingReplacement {
    OrderId old_order_id = 0;
    OrderId new_order_id = 0;
    RequestId request_id = 0;
    Side side = Side::BID;
    Price new_price = 0;
    Quantity new_quantity = 0;
};

class TradingAgent : public Agent {
public:
    // Takes Kernel* as the explicit, private simulation scheduling dependency
    TradingAgent(AgentId id, Kernel* kernel, std::unique_ptr<ITradingStrategy> strategy, std::unique_ptr<ILatencyModel> latency_model, uint64_t random_seed, Cash initial_cash = 0, Quantity initial_position = 0);

    AgentId get_id() const override { return id_; }
    void kernel_starting(SimTime start_time) override;
    void wakeup(SimTime current_time) override;
    void receive_message(SimTime current_time, AgentId sender_id, std::unique_ptr<Message> msg) override;

    // Portfolio and Accounting Observability (Phase 7B)
    Cash get_cash() const { return cash_; }
    Quantity get_position() const { return position_; }
    Quantity get_holdings() const { return position_; }

    // Order Lifecycle Observability (Phase 7A)
    const std::unordered_map<OrderId, TrackedOrder>& get_open_orders() const { return open_orders_; }
    std::optional<TrackedOrder> get_order(OrderId order_id) const;
    bool has_open_order(OrderId order_id) const;
    std::optional<TrackedOrder> get_terminal_order(OrderId order_id) const;
    size_t get_open_order_count() const { return open_orders_.size(); }
    size_t get_terminal_order_count() const { return terminal_orders_.size(); }
    void clear_terminal_history();

    // Pending mutation observability (Phase 7A / 7C)
    size_t get_pending_cancellation_count() const { return pending_cancellations_.size(); }
    size_t get_pending_modification_count() const { return pending_modifications_.size(); }
    size_t get_pending_replacement_count() const { return pending_replacements_.size(); }
    bool is_pending_cancellation(OrderId order_id) const { return pending_cancellations_.count(order_id) > 0; }
    bool is_pending_modification(OrderId order_id) const { return pending_modifications_.count(order_id) > 0; }
    bool has_pending_replacement_for_parent(OrderId parent_id) const {
        for (const auto& kv : pending_replacements_) {
            if (kv.second.old_order_id == parent_id) return true;
        }
        return false;
    }
    RequestId get_pending_cancellation_request_id(OrderId order_id) const {
        auto it = pending_cancellations_.find(order_id);
        return (it != pending_cancellations_.end()) ? it->second : 0;
    }
    RequestId get_pending_modification_request_id(OrderId order_id) const {
        auto it = pending_modifications_.find(order_id);
        return (it != pending_modifications_.end()) ? it->second.request_id : 0;
    }
    RequestId get_pending_replacement_request_id(OrderId parent_id) const {
        for (const auto& kv : pending_replacements_) {
            if (kv.second.old_order_id == parent_id) return kv.second.request_id;
        }
        return 0;
    }

    // Exchange response handlers (Phase 7A / 7C)
    void handle_order_accepted(const OrderAcceptedMsg* msg);
    void handle_order_executed(const OrderExecutedMsg* msg);
    void handle_order_cancelled(const OrderCancelledMsg* msg);
    void handle_order_modified(const OrderModifiedMsg* msg);
    void handle_order_replaced(const OrderReplacedMsg* msg);
    void handle_cancel_rejected(const CancelRejectedMsg* msg);
    void handle_modify_rejected(const ModifyRejectedMsg* msg);
    void handle_replace_rejected(const ReplaceRejectedMsg* msg);
    void handle_order_rejected(const OrderRejectedMsg* msg);
    void handle_market_closed(const MarketClosedMsg* msg);

    // Market data observability and operations (Phase 7E)
    const std::optional<MarketDataSnapshot>& get_last_market_data() const { return last_market_data_; }
    RequestId get_last_market_data_request_id() const { return last_market_data_request_id_; }
    bool is_pending_query(RequestId req_id) const { return pending_queries_.count(req_id) > 0; }
    size_t get_pending_query_count() const { return pending_queries_.size(); }
    void query_market_data(SimTime current_time, uint32_t depth = 0, RequestId request_id = 0, AgentId exchange_id = 0);
    void subscribe_market_data(SimTime current_time, SubscriptionType sub_type, uint32_t depth = 0, AgentId exchange_id = 0);
    void unsubscribe_market_data(SimTime current_time, AgentId exchange_id = 0);
    void handle_market_data_response(SimTime current_time, const MarketDataResponseMsg* msg);
    void handle_market_data_update(SimTime current_time, const MarketDataUpdateMsg* msg);

private:
    AgentId id_;
    Kernel* kernel_; // Explicit scheduling dependency, hidden from Strategy
    std::unique_ptr<ITradingStrategy> strategy_;
    std::unique_ptr<ILatencyModel> latency_model_;
    RandomGenerator rng_;
    uint32_t local_order_id_counter_ = 0;
    uint32_t local_request_id_counter_ = 0;
    
    Cash cash_;
    Quantity position_;
    bool mkt_closed_ = false;

    // Market data snapshot and query tracking (Phase 7E)
    std::optional<MarketDataSnapshot> last_market_data_;
    RequestId last_market_data_request_id_ = 0;
    std::unordered_set<RequestId> pending_queries_;

    // Order lifecycle tracking (Phase 7A)
    std::unordered_map<OrderId, TrackedOrder> open_orders_;
    std::unordered_map<OrderId, TrackedOrder> terminal_orders_;
    static constexpr size_t MAX_TERMINAL_HISTORY = 1000;
    std::deque<OrderId> terminal_order_fifo_;

    std::unordered_map<OrderId, RequestId> pending_cancellations_; // target_order_id -> request_id
    std::unordered_map<OrderId, PendingModification> pending_modifications_; // target_order_id -> mod info
    std::unordered_map<OrderId, PendingReplacement> pending_replacements_; // new_order_id -> replacement info

    void record_terminal_order(const TrackedOrder& order);
    void execute_actions(SimTime current_time, const std::vector<OrderAction>& actions);
};

} // namespace abides
