#include <iostream>
#include <iomanip>
#include "core/Kernel.hpp"
#include "agents/ExchangeAgent.hpp"
#include "core/Message.hpp"
#include <vector>

using namespace abides;

class TraceCollector : public Agent {
public:
    AgentId id_;
    TraceCollector(AgentId id) : id_(id) {}
    
    AgentId get_id() const override { return id_; }
    void receive_message(SimTime current_time, AgentId sender_id, std::unique_ptr<Message> msg) override {
        // simulation_time, sender, recipient, message_type, order_id, agent_id, side, price, quantity, execution_price, execution_quantity
        
        std::cout << current_time << "," << sender_id << "," << id_ << ",";
        
        if (auto* m = dynamic_cast<OrderAcceptedMsg*>(msg.get())) {
            std::cout << "OrderAcceptedMsg," << m->order.order_id << "," << m->order.agent_id << "," 
                      << (m->order.side == Side::BID ? "BID" : "ASK") << "," << m->order.limit_price << "," << m->order.remaining_quantity 
                      << ",," << std::endl;
        } else if (auto* m = dynamic_cast<OrderExecutedMsg*>(msg.get())) {
            std::cout << "OrderExecutedMsg," << m->order_id << ",,," << "," 
                      << "," << m->execution_price << "," << m->execution_quantity << std::endl;
        } else if (auto* m = dynamic_cast<OrderCancelledMsg*>(msg.get())) {
            std::cout << "OrderCancelledMsg," << m->order_id << ",,,,,," << std::endl;
        } else if (auto* m = dynamic_cast<OrderModifiedMsg*>(msg.get())) {
            std::cout << "OrderModifiedMsg," << m->order_id << ",,,,," << m->new_quantity << ",," << std::endl;
        } else if (auto* m = dynamic_cast<OrderReplacedMsg*>(msg.get())) {
            std::cout << "OrderReplacedMsg," << m->old_order_id << ",,,,," << "NEW_ID:" << m->new_order_id << ",," << std::endl;
        }
    }
};

int main() {
    std::cout << "time,sender,recipient,message_type,order_id,agent_id,side,price,quantity,execution_price,execution_quantity" << std::endl;
    Kernel kernel(0);
    ExchangeAgent exchange(0, &kernel, 1, 0, 1000); // 1 compute delay
    kernel.register_agent(&exchange);
    
    TraceCollector a1(1); // buyer
    TraceCollector a2(2); // seller
    TraceCollector a3(3); // seller
    kernel.register_agent(&a1);
    kernel.register_agent(&a2);
    kernel.register_agent(&a3);
    
    // 2-4 agents, few resting, one crossing, partial fill, cancellation, modify/replace, market order
    
    // a2 places ASK 10 at 105
    kernel.inject_external_event(10, 2, 0, std::make_unique<OrderMsg>(2001, OrderType::LIMIT, Side::ASK, 105, 10));
    // a3 places ASK 10 at 106
    kernel.inject_external_event(11, 3, 0, std::make_unique<OrderMsg>(3001, OrderType::LIMIT, Side::ASK, 106, 10));
    
    // a1 places BID 5 at 100
    kernel.inject_external_event(20, 1, 0, std::make_unique<OrderMsg>(1001, OrderType::LIMIT, Side::BID, 100, 5));
    
    // a1 replaces 1001 to 110, qty 15 (crosses 105 for 10, 106 for 5)
    kernel.inject_external_event(30, 1, 0, std::make_unique<ReplaceMsg>(1001, 1002, Side::BID, 110, 15));
    
    // a2 cancels remaining (wait, a2 was fully filled)
    // a3 cancels remaining (5 left of 3001)
    kernel.inject_external_event(40, 3, 0, std::make_unique<CancelMsg>(3001));
    
    // a2 places Market order BID 5
    kernel.inject_external_event(50, 2, 0, std::make_unique<OrderMsg>(2002, OrderType::MARKET, Side::BID, 0, 5));
    
    kernel.run();
    
    return 0;
}
