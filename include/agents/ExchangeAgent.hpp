#pragma once
#include "core/Agent.hpp"
#include "core/Kernel.hpp"
#include "core/Message.hpp"
#include "domain/OrderBook.hpp"
#include <string>
#include <unordered_set>
#include <unordered_map>

namespace abides {

class SimulationLogger;

class ExchangeAgent : public Agent {
public:
    ExchangeAgent(AgentId id, Kernel* kernel, SimTime computation_delay, SimTime mkt_open, SimTime mkt_close, SimulationLogger* logger = nullptr, Price tick_size = 1);

    AgentId get_id() const override { return id_; }
    void receive_message(SimTime current_time, AgentId sender_id, std::unique_ptr<Message> msg) override;

    MarketSession get_session_state(SimTime current_time) const;
    bool is_halted() const { return is_halted_; }
    const OrderBook& get_order_book() const { return order_book_; }
    bool is_order_resting(OrderId id) const { return resting_leaves_.count(id) > 0; }
    bool is_order_terminal(OrderId id) const { return terminal_orders_.count(id) > 0; }

    MarketDataSnapshot create_market_data_snapshot(SimTime current_time, uint32_t depth = 0) const;
    size_t get_subscriber_count() const { return subscribers_.size(); }
    bool is_subscribed(AgentId id) const { return subscribers_.count(id) > 0; }
    Price get_last_trade_price() const { return last_trade_price_; }
    uint64_t get_next_snapshot_sequence() const { return next_snapshot_sequence_; }

    Price get_tick_size() const { return tick_size_; }

    void set_logger(SimulationLogger* logger) { logger_ = logger; }
    SimulationLogger* get_logger() const { return logger_; }
    void set_symbol(const std::string& symbol) { symbol_ = symbol; }
    const std::string& get_symbol() const { return symbol_; }

private:
    AgentId id_;
    Kernel* kernel_;
    SimTime computation_delay_;
    SimTime mkt_open_;
    SimTime mkt_close_;
    SimulationLogger* logger_ = nullptr;
    Price tick_size_ = 1;
    std::string symbol_ = "ABM";
    bool is_halted_ = false;
    Price last_trade_price_ = 0;
    mutable uint64_t next_snapshot_sequence_ = 1;
    
    OrderBook order_book_;
    std::unordered_set<OrderId> terminal_orders_;
    std::unordered_map<OrderId, Quantity> resting_leaves_;

    struct SubscriptionInfo {
        SubscriptionType type;
        uint32_t depth;
    };
    std::map<AgentId, SubscriptionInfo> subscribers_;

    void handle_order_msg(SimTime current_time, AgentId sender_id, OrderMsg* msg);
    void handle_cancel_msg(SimTime current_time, AgentId sender_id, CancelMsg* msg);
    void handle_modify_msg(SimTime current_time, AgentId sender_id, ModifyMsg* msg);
    void handle_replace_msg(SimTime current_time, AgentId sender_id, ReplaceMsg* msg);
    void handle_halt_msg(SimTime current_time, AgentId sender_id);
    void handle_resume_msg(SimTime current_time, AgentId sender_id);
    
    void handle_market_data_query(SimTime current_time, AgentId sender_id, MarketDataQueryMsg* msg);
    void handle_subscribe_msg(SimTime current_time, AgentId sender_id, MarketDataSubscribeMsg* msg);
    void handle_unsubscribe_msg(AgentId sender_id);
    void notify_subscribers(SimTime current_time);
    void log_current_orderbook(SimTime current_time);

    void process_match_results(SimTime current_time, const std::vector<MatchResult>& results, Side incoming_side = Side::BID, Quantity incoming_quantity = 0, OrderType incoming_type = OrderType::LIMIT);
};

} // namespace abides
