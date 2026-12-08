#include "agents/ExchangeAgent.hpp"
#include "logging/SimulationLogger.hpp"
#include <stdexcept>

namespace abides {

ExchangeAgent::ExchangeAgent(AgentId id, Kernel* kernel, SimTime computation_delay, SimTime mkt_open, SimTime mkt_close, SimulationLogger* logger, Price tick_size)
    : id_(id), kernel_(kernel), computation_delay_(computation_delay), mkt_open_(mkt_open), mkt_close_(mkt_close), logger_(logger), tick_size_(tick_size) {
    if (tick_size_ <= 0) {
        throw std::invalid_argument("ExchangeAgent: tick_size must be strictly positive (> 0)");
    }
}

MarketSession ExchangeAgent::get_session_state(SimTime current_time) const {
    if (current_time < mkt_open_) {
        return MarketSession::PRE_OPEN;
    }
    if (current_time >= mkt_close_) {
        return MarketSession::POST_CLOSE;
    }
    if (is_halted_) {
        return MarketSession::HALTED;
    }
    return MarketSession::CONTINUOUS_TRADING;
}

void ExchangeAgent::handle_halt_msg(SimTime current_time, AgentId /*sender_id*/) {
    if (current_time >= mkt_open_ && current_time < mkt_close_ && !is_halted_) {
        is_halted_ = true;
        notify_subscribers(current_time);
    }
}

void ExchangeAgent::handle_resume_msg(SimTime current_time, AgentId /*sender_id*/) {
    if (is_halted_ && current_time < mkt_close_) {
        is_halted_ = false;
        notify_subscribers(current_time);
    }
}

void ExchangeAgent::receive_message(SimTime current_time, AgentId sender_id, std::unique_ptr<Message> msg) {
    if (dynamic_cast<HaltTradingMsg*>(msg.get()) != nullptr) {
        handle_halt_msg(current_time, sender_id);
        return;
    } else if (dynamic_cast<ResumeTradingMsg*>(msg.get()) != nullptr) {
        handle_resume_msg(current_time, sender_id);
        return;
    }

    MarketSession session = get_session_state(current_time);

    if (auto* m = dynamic_cast<OrderMsg*>(msg.get())) {
        if (session == MarketSession::CONTINUOUS_TRADING) {
            handle_order_msg(current_time, sender_id, m);
        } else if (session == MarketSession::HALTED) {
            if (logger_) {
                logger_->log_order_event(current_time, "REJECT", m->order_id, sender_id, m->side, m->type, m->price, m->quantity, 0, "TRADING_HALTED");
            }
            kernel_->schedule_message(current_time + computation_delay_, id_, sender_id,
                std::make_unique<OrderRejectedMsg>(m->order_id, RejectionReason::TRADING_HALTED));
        } else {
            // PRE_OPEN or POST_CLOSE
            if (logger_) {
                logger_->log_order_event(current_time, "REJECT", m->order_id, sender_id, m->side, m->type, m->price, m->quantity, 0, "MARKET_CLOSED");
            }
            kernel_->schedule_message(current_time + computation_delay_, id_, sender_id,
                std::make_unique<OrderRejectedMsg>(m->order_id, RejectionReason::MARKET_CLOSED));
            kernel_->schedule_message(current_time + computation_delay_, id_, sender_id,
                std::make_unique<MarketClosedMsg>());
        }
    } else if (auto* m = dynamic_cast<CancelMsg*>(msg.get())) {
        if (session == MarketSession::CONTINUOUS_TRADING || session == MarketSession::HALTED) {
            handle_cancel_msg(current_time, sender_id, m);
        } else {
            // PRE_OPEN or POST_CLOSE
            if (logger_) {
                logger_->log_order_event(current_time, "REJECT", m->target_order_id, sender_id, std::nullopt, std::nullopt, 0, 0, 0, "MARKET_CLOSED");
            }
            kernel_->schedule_message(current_time + computation_delay_, id_, sender_id,
                std::make_unique<CancelRejectedMsg>(m->target_order_id, m->request_id, RejectionReason::MARKET_CLOSED));
        }
    } else if (auto* m = dynamic_cast<ModifyMsg*>(msg.get())) {
        if (session == MarketSession::CONTINUOUS_TRADING) {
            handle_modify_msg(current_time, sender_id, m);
        } else if (session == MarketSession::HALTED) {
            if (logger_) {
                logger_->log_order_event(current_time, "REJECT", m->target_order_id, sender_id, std::nullopt, std::nullopt, 0, m->new_quantity, 0, "TRADING_HALTED");
            }
            kernel_->schedule_message(current_time + computation_delay_, id_, sender_id,
                std::make_unique<ModifyRejectedMsg>(m->target_order_id, m->request_id, RejectionReason::TRADING_HALTED));
        } else {
            // PRE_OPEN or POST_CLOSE
            if (logger_) {
                logger_->log_order_event(current_time, "REJECT", m->target_order_id, sender_id, std::nullopt, std::nullopt, 0, m->new_quantity, 0, "MARKET_CLOSED");
            }
            kernel_->schedule_message(current_time + computation_delay_, id_, sender_id,
                std::make_unique<ModifyRejectedMsg>(m->target_order_id, m->request_id, RejectionReason::MARKET_CLOSED));
        }
    } else if (auto* m = dynamic_cast<ReplaceMsg*>(msg.get())) {
        if (session == MarketSession::CONTINUOUS_TRADING) {
            handle_replace_msg(current_time, sender_id, m);
        } else if (session == MarketSession::HALTED) {
            if (logger_) {
                logger_->log_order_event(current_time, "REJECT", m->new_order_id, sender_id, m->side, OrderType::LIMIT, m->new_price, m->new_quantity, 0, "TRADING_HALTED");
            }
            kernel_->schedule_message(current_time + computation_delay_, id_, sender_id,
                std::make_unique<ReplaceRejectedMsg>(m->target_order_id, m->new_order_id, m->request_id, RejectionReason::TRADING_HALTED));
        } else {
            // PRE_OPEN or POST_CLOSE
            if (logger_) {
                logger_->log_order_event(current_time, "REJECT", m->new_order_id, sender_id, m->side, OrderType::LIMIT, m->new_price, m->new_quantity, 0, "MARKET_CLOSED");
            }
            kernel_->schedule_message(current_time + computation_delay_, id_, sender_id,
                std::make_unique<ReplaceRejectedMsg>(m->target_order_id, m->new_order_id, m->request_id, RejectionReason::MARKET_CLOSED));
        }
    } else if (auto* m = dynamic_cast<MarketDataQueryMsg*>(msg.get())) {
        handle_market_data_query(current_time, sender_id, m);
    } else if (auto* m = dynamic_cast<MarketDataSubscribeMsg*>(msg.get())) {
        handle_subscribe_msg(current_time, sender_id, m);
    } else if (dynamic_cast<MarketDataUnsubscribeMsg*>(msg.get()) != nullptr) {
        handle_unsubscribe_msg(sender_id);
    }
}

void ExchangeAgent::handle_order_msg(SimTime current_time, AgentId sender_id, OrderMsg* msg) {
    if (msg->quantity <= 0 || (msg->type == OrderType::LIMIT && msg->price <= 0)) {
        if (logger_) {
            logger_->log_order_event(current_time, "REJECT", msg->order_id, sender_id, msg->side, msg->type, msg->price, msg->quantity, 0, "INVALID_QUANTITY_OR_PRICE");
        }
        kernel_->schedule_message(current_time + computation_delay_, id_, sender_id,
            std::make_unique<OrderRejectedMsg>(msg->order_id, RejectionReason::INVALID_QUANTITY_OR_PRICE));
        return;
    }

    if (msg->type == OrderType::LIMIT && (msg->price % tick_size_ != 0)) {
        if (logger_) {
            logger_->log_order_event(current_time, "REJECT", msg->order_id, sender_id, msg->side, msg->type, msg->price, msg->quantity, 0, "INVALID_TICK_SIZE");
        }
        kernel_->schedule_message(current_time + computation_delay_, id_, sender_id,
            std::make_unique<OrderRejectedMsg>(msg->order_id, RejectionReason::INVALID_TICK_SIZE));
        return;
    }

    if (logger_) {
        logger_->log_order_event(current_time, "SUBMIT", msg->order_id, sender_id, msg->side, msg->type, msg->price, msg->quantity, msg->quantity, "");
    }

    Order order(msg->order_id, sender_id, msg->type, msg->side, msg->price, msg->quantity, current_time, msg->is_hidden, msg->is_price_to_comply, msg->is_post_only);

    if (msg->type == OrderType::MARKET) {
        terminal_orders_.insert(msg->order_id);
        std::vector<MatchResult> results = order_book_.handle_market_order(order);
        process_match_results(current_time, results, msg->side, msg->quantity, OrderType::MARKET);
        if (!results.empty()) {
            notify_subscribers(current_time);
        } else if (logger_) {
            log_current_orderbook(current_time);
        }
    } else {
        std::vector<MatchResult> results = order_book_.handle_limit_order(order);
        process_match_results(current_time, results, msg->side, msg->quantity, OrderType::LIMIT);
        
        Quantity filled_quantity = 0;
        for (const auto& r : results) {
            filled_quantity += r.execution_quantity;
        }
        
        if (filled_quantity < msg->quantity) {
            // It rested partially or fully
            resting_leaves_[msg->order_id] = msg->quantity - filled_quantity;
            Order resting_order = order;
            resting_order.remaining_quantity = msg->quantity - filled_quantity;
            resting_order.status = (filled_quantity > 0) ? OrderStatus::PARTIALLY_FILLED : OrderStatus::ACCEPTED;
            
            if (logger_) {
                logger_->log_order_event(current_time, "ACCEPT", msg->order_id, sender_id, msg->side, msg->type, msg->price, msg->quantity, resting_order.remaining_quantity, "");
            }
            kernel_->schedule_message(current_time + computation_delay_, id_, sender_id, std::make_unique<OrderAcceptedMsg>(resting_order));
        } else {
            terminal_orders_.insert(msg->order_id);
        }
        notify_subscribers(current_time);
    }
}

void ExchangeAgent::process_match_results(SimTime current_time, const std::vector<MatchResult>& results, Side incoming_side, Quantity incoming_quantity, OrderType incoming_type) {
    Quantity incoming_remaining = incoming_quantity;
    for (const auto& r : results) {
        last_trade_price_ = r.execution_price;
        auto it = resting_leaves_.find(r.resting_order_id);
        Quantity resting_remaining = 0;
        if (it != resting_leaves_.end()) {
            if (it->second <= r.execution_quantity) {
                resting_remaining = 0;
                resting_leaves_.erase(it);
                terminal_orders_.insert(r.resting_order_id);
            } else {
                it->second -= r.execution_quantity;
                resting_remaining = it->second;
            }
        }

        if (incoming_remaining >= r.execution_quantity) {
            incoming_remaining -= r.execution_quantity;
        } else {
            incoming_remaining = 0;
        }

        if (logger_) {
            AgentId buyer_agent_id = (incoming_side == Side::BID) ? r.incoming_agent_id : r.resting_agent_id;
            AgentId seller_agent_id = (incoming_side == Side::BID) ? r.resting_agent_id : r.incoming_agent_id;
            OrderId buyer_order_id = (incoming_side == Side::BID) ? r.incoming_order_id : r.resting_order_id;
            OrderId seller_order_id = (incoming_side == Side::BID) ? r.resting_order_id : r.incoming_order_id;
            std::string aggressor_side = (incoming_side == Side::BID) ? "BUY" : "SELL";

            logger_->log_trade(
                current_time,
                symbol_,
                r.execution_price,
                r.execution_quantity,
                buyer_agent_id,
                seller_agent_id,
                buyer_order_id,
                seller_order_id,
                aggressor_side,
                r.resting_order_id,
                r.incoming_order_id
            );

            Side resting_side = (incoming_side == Side::BID) ? Side::ASK : Side::BID;
            logger_->log_order_event(
                current_time,
                "EXECUTE",
                r.resting_order_id,
                r.resting_agent_id,
                resting_side,
                OrderType::LIMIT,
                r.execution_price,
                r.execution_quantity,
                resting_remaining,
                ""
            );

            logger_->log_order_event(
                current_time,
                "EXECUTE",
                r.incoming_order_id,
                r.incoming_agent_id,
                incoming_side,
                incoming_type,
                r.execution_price,
                r.execution_quantity,
                incoming_remaining,
                ""
            );
        }

        kernel_->schedule_message(current_time + computation_delay_, id_, r.resting_agent_id, std::make_unique<OrderExecutedMsg>(r.resting_order_id, r.execution_price, r.execution_quantity));
        kernel_->schedule_message(current_time + computation_delay_, id_, r.incoming_agent_id, std::make_unique<OrderExecutedMsg>(r.incoming_order_id, r.execution_price, r.execution_quantity));
    }
}

void ExchangeAgent::handle_cancel_msg(SimTime current_time, AgentId sender_id, CancelMsg* msg) {
    bool success = order_book_.cancel_order(msg->target_order_id);
    if (success) {
        resting_leaves_.erase(msg->target_order_id);
        terminal_orders_.insert(msg->target_order_id);
        if (logger_) {
            logger_->log_order_event(current_time, "CANCEL", msg->target_order_id, sender_id, std::nullopt, std::nullopt, 0, 0, 0, "");
        }
        kernel_->schedule_message(current_time + computation_delay_, id_, sender_id, std::make_unique<OrderCancelledMsg>(msg->target_order_id, msg->request_id));
        notify_subscribers(current_time);
    } else {
        RejectionReason reason = terminal_orders_.count(msg->target_order_id) ? RejectionReason::ALREADY_TERMINAL : RejectionReason::UNKNOWN_ORDER;
        if (logger_) {
            logger_->log_order_event(current_time, "REJECT", msg->target_order_id, sender_id, std::nullopt, std::nullopt, 0, 0, 0,
                (reason == RejectionReason::ALREADY_TERMINAL) ? "ALREADY_TERMINAL" : "UNKNOWN_ORDER");
        }
        kernel_->schedule_message(current_time + computation_delay_, id_, sender_id, std::make_unique<CancelRejectedMsg>(msg->target_order_id, msg->request_id, reason));
    }
}

void ExchangeAgent::handle_modify_msg(SimTime current_time, AgentId sender_id, ModifyMsg* msg) {
    if (msg->new_quantity <= 0) {
        if (logger_) {
            logger_->log_order_event(current_time, "REJECT", msg->target_order_id, sender_id, std::nullopt, std::nullopt, 0, msg->new_quantity, 0, "INVALID_QUANTITY_OR_PRICE");
        }
        kernel_->schedule_message(current_time + computation_delay_, id_, sender_id, std::make_unique<ModifyRejectedMsg>(msg->target_order_id, msg->request_id, RejectionReason::INVALID_QUANTITY_OR_PRICE));
        return;
    }
    bool success = order_book_.modify_order_quantity(msg->target_order_id, msg->new_quantity);
    if (success) {
        resting_leaves_[msg->target_order_id] = msg->new_quantity;
        if (logger_) {
            logger_->log_order_event(current_time, "MODIFY", msg->target_order_id, sender_id, std::nullopt, std::nullopt, 0, msg->new_quantity, msg->new_quantity, "");
        }
        kernel_->schedule_message(current_time + computation_delay_, id_, sender_id, std::make_unique<OrderModifiedMsg>(msg->target_order_id, msg->new_quantity, msg->request_id));
        notify_subscribers(current_time);
    } else {
        RejectionReason reason = terminal_orders_.count(msg->target_order_id) ? RejectionReason::ALREADY_TERMINAL : RejectionReason::UNKNOWN_ORDER;
        if (logger_) {
            logger_->log_order_event(current_time, "REJECT", msg->target_order_id, sender_id, std::nullopt, std::nullopt, 0, msg->new_quantity, 0,
                (reason == RejectionReason::ALREADY_TERMINAL) ? "ALREADY_TERMINAL" : "UNKNOWN_ORDER");
        }
        kernel_->schedule_message(current_time + computation_delay_, id_, sender_id, std::make_unique<ModifyRejectedMsg>(msg->target_order_id, msg->request_id, reason));
    }
}

void ExchangeAgent::handle_replace_msg(SimTime current_time, AgentId sender_id, ReplaceMsg* msg) {
    if (msg->new_quantity <= 0 || msg->new_price <= 0) {
        if (logger_) {
            logger_->log_order_event(current_time, "REJECT", msg->new_order_id, sender_id, msg->side, OrderType::LIMIT, msg->new_price, msg->new_quantity, 0, "INVALID_QUANTITY_OR_PRICE");
        }
        kernel_->schedule_message(current_time + computation_delay_, id_, sender_id, std::make_unique<ReplaceRejectedMsg>(msg->target_order_id, msg->new_order_id, msg->request_id, RejectionReason::INVALID_QUANTITY_OR_PRICE));
        return;
    }
    
    if (msg->new_price % tick_size_ != 0) {
        if (logger_) {
            logger_->log_order_event(current_time, "REJECT", msg->new_order_id, sender_id, msg->side, OrderType::LIMIT, msg->new_price, msg->new_quantity, 0, "INVALID_TICK_SIZE");
        }
        kernel_->schedule_message(current_time + computation_delay_, id_, sender_id, std::make_unique<ReplaceRejectedMsg>(msg->target_order_id, msg->new_order_id, msg->request_id, RejectionReason::INVALID_TICK_SIZE));
        return;
    }
    
    Order new_order(msg->new_order_id, sender_id, OrderType::LIMIT, msg->side, msg->new_price, msg->new_quantity, current_time);
    
    auto replace_result = order_book_.replace_order(msg->target_order_id, new_order);
    if (replace_result.has_value()) {
        resting_leaves_.erase(msg->target_order_id);
        terminal_orders_.insert(msg->target_order_id);
        if (logger_) {
            logger_->log_order_event(current_time, "REPLACE", msg->target_order_id, sender_id, msg->side, OrderType::LIMIT, msg->new_price, msg->new_quantity, msg->new_quantity, "");
        }
        kernel_->schedule_message(current_time + computation_delay_, id_, sender_id, std::make_unique<OrderReplacedMsg>(msg->target_order_id, msg->new_order_id, msg->request_id));
        process_match_results(current_time, replace_result.value(), msg->side, msg->new_quantity, OrderType::LIMIT);
        
        // Also check if new_order rested
        Quantity filled_quantity = 0;
        for (const auto& r : replace_result.value()) {
            filled_quantity += r.execution_quantity;
        }
        
        if (filled_quantity < msg->new_quantity) {
            resting_leaves_[msg->new_order_id] = msg->new_quantity - filled_quantity;
            Order resting_order = new_order;
            resting_order.remaining_quantity = msg->new_quantity - filled_quantity;
            resting_order.status = (filled_quantity > 0) ? OrderStatus::PARTIALLY_FILLED : OrderStatus::ACCEPTED;
            if (logger_) {
                logger_->log_order_event(current_time, "ACCEPT", msg->new_order_id, sender_id, msg->side, OrderType::LIMIT, msg->new_price, msg->new_quantity, resting_order.remaining_quantity, "");
            }
            kernel_->schedule_message(current_time + computation_delay_, id_, sender_id, std::make_unique<OrderAcceptedMsg>(resting_order));
        } else {
            terminal_orders_.insert(msg->new_order_id);
        }
        notify_subscribers(current_time);
    } else {
        RejectionReason reason = terminal_orders_.count(msg->target_order_id) ? RejectionReason::ALREADY_TERMINAL : RejectionReason::UNKNOWN_ORDER;
        if (logger_) {
            logger_->log_order_event(current_time, "REJECT", msg->new_order_id, sender_id, msg->side, OrderType::LIMIT, msg->new_price, msg->new_quantity, 0,
                (reason == RejectionReason::ALREADY_TERMINAL) ? "ALREADY_TERMINAL" : "UNKNOWN_ORDER");
        }
        kernel_->schedule_message(current_time + computation_delay_, id_, sender_id, std::make_unique<ReplaceRejectedMsg>(msg->target_order_id, msg->new_order_id, msg->request_id, reason));
    }
}

MarketDataSnapshot ExchangeAgent::create_market_data_snapshot(SimTime current_time, uint32_t depth) const {
    MarketDataSnapshot snap;
    snap.sequence_number = next_snapshot_sequence_++;
    snap.timestamp = current_time;
    snap.session = get_session_state(current_time);
    snap.last_trade_price = last_trade_price_;
    
    auto best_b = order_book_.get_best_bid();
    if (best_b.has_value()) {
        snap.best_bid = PriceLevelData{best_b->first, best_b->second};
    }
    auto best_a = order_book_.get_best_ask();
    if (best_a.has_value()) {
        snap.best_ask = PriceLevelData{best_a->first, best_a->second};
    }
    
    auto b_depth = order_book_.get_bid_depth(depth);
    for (const auto& p_q : b_depth) {
        snap.bids.push_back(PriceLevelData{p_q.first, p_q.second});
    }
    auto a_depth = order_book_.get_ask_depth(depth);
    for (const auto& p_q : a_depth) {
        snap.asks.push_back(PriceLevelData{p_q.first, p_q.second});
    }
    return snap;
}

void ExchangeAgent::handle_market_data_query(SimTime current_time, AgentId sender_id, MarketDataQueryMsg* msg) {
    MarketDataSnapshot snap = create_market_data_snapshot(current_time, msg->depth);
    kernel_->schedule_message(current_time + computation_delay_, id_, sender_id,
        std::make_unique<MarketDataResponseMsg>(msg->request_id, std::move(snap)));
}

void ExchangeAgent::handle_subscribe_msg(SimTime current_time, AgentId sender_id, MarketDataSubscribeMsg* msg) {
    subscribers_[sender_id] = SubscriptionInfo{msg->type, msg->depth};
    MarketDataSnapshot snap = create_market_data_snapshot(current_time, (msg->type == SubscriptionType::TOP_OF_BOOK) ? 1 : msg->depth);
    kernel_->schedule_message(current_time + computation_delay_, id_, sender_id,
        std::make_unique<MarketDataUpdateMsg>(std::move(snap)));
}

void ExchangeAgent::handle_unsubscribe_msg(AgentId sender_id) {
    subscribers_.erase(sender_id);
}

void ExchangeAgent::log_current_orderbook(SimTime current_time) {
    if (!logger_) return;
    auto best_b = order_book_.get_best_bid();
    auto best_a = order_book_.get_best_ask();
    auto b_depth = order_book_.get_bid_depth(2);
    auto a_depth = order_book_.get_ask_depth(2);

    std::optional<Price> best_bid_p;
    Quantity best_bid_q = 0;
    if (best_b.has_value()) {
        best_bid_p = best_b->first;
        best_bid_q = best_b->second;
    }

    std::optional<Price> best_ask_p;
    Quantity best_ask_q = 0;
    if (best_a.has_value()) {
        best_ask_p = best_a->first;
        best_ask_q = best_a->second;
    }

    std::optional<Price> bid_d1_p;
    Quantity bid_d1_q = 0;
    if (b_depth.size() > 1) {
        bid_d1_p = b_depth[1].first;
        bid_d1_q = b_depth[1].second;
    }

    std::optional<Price> ask_d1_p;
    Quantity ask_d1_q = 0;
    if (a_depth.size() > 1) {
        ask_d1_p = a_depth[1].first;
        ask_d1_q = a_depth[1].second;
    }

    logger_->log_orderbook_snapshot(
        current_time,
        symbol_,
        best_bid_p,
        best_bid_q,
        best_ask_p,
        best_ask_q,
        bid_d1_p,
        bid_d1_q,
        ask_d1_p,
        ask_d1_q
    );
}

void ExchangeAgent::notify_subscribers(SimTime current_time) {
    if (logger_) {
        log_current_orderbook(current_time);
    }
    if (subscribers_.empty()) return;
    for (const auto& [sub_id, info] : subscribers_) {
        MarketDataSnapshot snap = create_market_data_snapshot(current_time, (info.type == SubscriptionType::TOP_OF_BOOK) ? 1 : info.depth);
        kernel_->schedule_message(current_time + computation_delay_, id_, sub_id,
            std::make_unique<MarketDataUpdateMsg>(std::move(snap)));
    }
}

} // namespace abides
