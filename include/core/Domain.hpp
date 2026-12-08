#pragma once
#include "core/Types.hpp"

namespace abides {

enum class ActionType { SUBMIT, CANCEL, MODIFY };

struct OrderAction {
    ActionType type;
    Side side;
    Price price;
    Quantity quantity;
    OrderId target_order_id;
};

struct MarketObservation {
    Price best_bid;
    Price best_ask;
    Quantity bid_volume;
    Quantity ask_volume;
    Price last_trade_price;
};

} // namespace abides
