#pragma once
#include "core/Types.hpp"
#include "domain/Order.hpp"
#include <memory>

namespace abides {

class Message {
public:
    virtual ~Message() = default;
};

// ==========================================
// Agent -> Exchange Messages
// ==========================================

class OrderMsg : public Message {
public:
    OrderId order_id;
    OrderType type;
    Side side;
    Price price;
    Quantity quantity;
    bool is_hidden;
    bool is_price_to_comply;
    bool is_post_only;

    OrderMsg(OrderId id, OrderType t, Side s, Price p, Quantity q, bool hidden = false, bool ptc = false, bool post = false)
        : order_id(id), type(t), side(s), price(p), quantity(q), is_hidden(hidden), is_price_to_comply(ptc), is_post_only(post) {}
};

class CancelMsg : public Message {
public:
    OrderId target_order_id;
    RequestId request_id;
    CancelMsg(OrderId id, RequestId req_id = 0) : target_order_id(id), request_id(req_id) {}
};

class ModifyMsg : public Message {
public:
    OrderId target_order_id;
    Quantity new_quantity;
    RequestId request_id;
    ModifyMsg(OrderId id, Quantity q, RequestId req_id = 0)
        : target_order_id(id), new_quantity(q), request_id(req_id) {}
};

class ReplaceMsg : public Message {
public:
    OrderId target_order_id;
    OrderId new_order_id;
    Side side;
    Price new_price;
    Quantity new_quantity;
    RequestId request_id;
    ReplaceMsg(OrderId id, OrderId nid, Side s, Price p, Quantity q, RequestId req_id = 0)
        : target_order_id(id), new_order_id(nid), side(s), new_price(p), new_quantity(q), request_id(req_id) {}
};

// ==========================================
// Exchange -> Agent Messages
// ==========================================

class OrderAcceptedMsg : public Message {
public:
    Order order;
    OrderAcceptedMsg(Order o) : order(o) {}
};

class OrderExecutedMsg : public Message {
public:
    OrderId order_id;
    Price execution_price;
    Quantity execution_quantity;
    OrderExecutedMsg(OrderId id, Price p, Quantity q)
        : order_id(id), execution_price(p), execution_quantity(q) {}
};

class OrderCancelledMsg : public Message {
public:
    OrderId order_id;
    RequestId request_id;
    OrderCancelledMsg(OrderId id, RequestId req_id = 0) : order_id(id), request_id(req_id) {}
};

class OrderModifiedMsg : public Message {
public:
    OrderId order_id;
    Quantity new_quantity;
    RequestId request_id;
    OrderModifiedMsg(OrderId id, Quantity q, RequestId req_id = 0)
        : order_id(id), new_quantity(q), request_id(req_id) {}
};

class OrderReplacedMsg : public Message {
public:
    OrderId old_order_id;
    OrderId new_order_id;
    RequestId request_id;
    OrderReplacedMsg(OrderId old_id, OrderId new_id, RequestId req_id = 0)
        : old_order_id(old_id), new_order_id(new_id), request_id(req_id) {}
};

class CancelRejectedMsg : public Message {
public:
    OrderId order_id;
    RequestId request_id;
    RejectionReason reason;
    CancelRejectedMsg(OrderId id, RequestId req_id = 0, RejectionReason r = RejectionReason::UNKNOWN_ORDER)
        : order_id(id), request_id(req_id), reason(r) {}
};

class ModifyRejectedMsg : public Message {
public:
    OrderId order_id;
    RequestId request_id;
    RejectionReason reason;
    ModifyRejectedMsg(OrderId id, RequestId req_id = 0, RejectionReason r = RejectionReason::UNKNOWN_ORDER)
        : order_id(id), request_id(req_id), reason(r) {}
};

class ReplaceRejectedMsg : public Message {
public:
    OrderId old_order_id;
    OrderId new_order_id;
    RequestId request_id;
    RejectionReason reason;
    ReplaceRejectedMsg(OrderId old_id, OrderId new_id, RequestId req_id = 0, RejectionReason r = RejectionReason::UNKNOWN_ORDER)
        : old_order_id(old_id), new_order_id(new_id), request_id(req_id), reason(r) {}
};

class MarketClosedMsg : public Message {
public:
    MarketClosedMsg() = default;
};

class OrderRejectedMsg : public Message {
public:
    OrderId order_id;
    RejectionReason reason;
    OrderRejectedMsg(OrderId id, RejectionReason r = RejectionReason::MARKET_CLOSED)
        : order_id(id), reason(r) {}
};

class HaltTradingMsg : public Message {
public:
    HaltTradingMsg() = default;
};

class ResumeTradingMsg : public Message {
public:
    ResumeTradingMsg() = default;
};

// ==========================================
// Market Data Queries and Subscriptions (Phase 7E)
// ==========================================

class MarketDataQueryMsg : public Message {
public:
    RequestId request_id;
    uint32_t depth;
    MarketDataQueryMsg(RequestId req_id = 0, uint32_t d = 0)
        : request_id(req_id), depth(d) {}
};

class MarketDataResponseMsg : public Message {
public:
    RequestId request_id;
    MarketDataSnapshot snapshot;
    MarketDataResponseMsg(RequestId req_id, MarketDataSnapshot snap)
        : request_id(req_id), snapshot(std::move(snap)) {}
};

class MarketDataSubscribeMsg : public Message {
public:
    SubscriptionType type;
    uint32_t depth;
    MarketDataSubscribeMsg(SubscriptionType t = SubscriptionType::TOP_OF_BOOK, uint32_t d = 0)
        : type(t), depth(d) {}
};

class MarketDataUnsubscribeMsg : public Message {
public:
    MarketDataUnsubscribeMsg() = default;
};

class MarketDataUpdateMsg : public Message {
public:
    MarketDataSnapshot snapshot;
    MarketDataUpdateMsg(MarketDataSnapshot snap)
        : snapshot(std::move(snap)) {}
};

} // namespace abides
