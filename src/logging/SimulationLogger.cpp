#include "logging/SimulationLogger.hpp"
#include <sstream>
#include <iomanip>

namespace abides {

SimulationLogger::SimulationLogger(SimulationLoggerConfig config)
    : config_(std::move(config)) {
    if (config_.run_id.empty() || config_.output_dir.rfind(config_.run_id) != std::string::npos) {
        run_dir_ = config_.output_dir;
    } else {
        run_dir_ = (std::filesystem::path(config_.output_dir) / config_.run_id).string();
    }

    open_streams();
    if (is_valid_) {
        write_headers();
    }
}

SimulationLogger::~SimulationLogger() {
    if (!finalized_ && is_valid_) {
        finalize(config_.stop_time, "INCOMPLETE");
    } else {
        close_streams();
    }
}

SimulationLogger::SimulationLogger(SimulationLogger&& other) noexcept
    : config_(std::move(other.config_)),
      run_dir_(std::move(other.run_dir_)),
      is_valid_(other.is_valid_),
      error_message_(std::move(other.error_message_)),
      finalized_(other.finalized_),
      trades_file_(std::move(other.trades_file_)),
      orderbook_file_(std::move(other.orderbook_file_)),
      order_events_file_(std::move(other.order_events_file_)),
      agent_summary_file_(std::move(other.agent_summary_file_)),
      total_trades_(other.total_trades_),
      total_volume_(other.total_volume_),
      total_order_events_(other.total_order_events_),
      total_snapshots_(other.total_snapshots_),
      agent_summaries_(std::move(other.agent_summaries_)) {
    other.is_valid_ = false;
    other.finalized_ = true;
}

SimulationLogger& SimulationLogger::operator=(SimulationLogger&& other) noexcept {
    if (this != &other) {
        if (!finalized_ && is_valid_) {
            finalize(config_.stop_time, "INCOMPLETE");
        } else {
            close_streams();
        }

        config_ = std::move(other.config_);
        run_dir_ = std::move(other.run_dir_);
        is_valid_ = other.is_valid_;
        error_message_ = std::move(other.error_message_);
        finalized_ = other.finalized_;
        trades_file_ = std::move(other.trades_file_);
        orderbook_file_ = std::move(other.orderbook_file_);
        order_events_file_ = std::move(other.order_events_file_);
        agent_summary_file_ = std::move(other.agent_summary_file_);
        total_trades_ = other.total_trades_;
        total_volume_ = other.total_volume_;
        total_order_events_ = other.total_order_events_;
        total_snapshots_ = other.total_snapshots_;
        agent_summaries_ = std::move(other.agent_summaries_);

        other.is_valid_ = false;
        other.finalized_ = true;
    }
    return *this;
}

void SimulationLogger::open_streams() {
    std::error_code ec;
    std::filesystem::create_directories(run_dir_, ec);
    if (ec) {
        is_valid_ = false;
        error_message_ = "Failed to create directory " + run_dir_ + ": " + ec.message();
        return;
    }

    if (config_.log_trades) {
        auto path = (std::filesystem::path(run_dir_) / "trades.csv").string();
        trades_file_.open(path, std::ios::out | std::ios::trunc);
        if (!trades_file_.is_open()) {
            is_valid_ = false;
            error_message_ = "Failed to open trades.csv at " + path;
            return;
        }
    }

    if (config_.log_orderbook) {
        auto path = (std::filesystem::path(run_dir_) / "orderbook.csv").string();
        orderbook_file_.open(path, std::ios::out | std::ios::trunc);
        if (!orderbook_file_.is_open()) {
            is_valid_ = false;
            error_message_ = "Failed to open orderbook.csv at " + path;
            return;
        }
    }

    if (config_.log_order_events) {
        auto path = (std::filesystem::path(run_dir_) / "order_events.csv").string();
        order_events_file_.open(path, std::ios::out | std::ios::trunc);
        if (!order_events_file_.is_open()) {
            is_valid_ = false;
            error_message_ = "Failed to open order_events.csv at " + path;
            return;
        }
    }

    if (config_.log_agent_summary) {
        auto path = (std::filesystem::path(run_dir_) / "agent_summary.csv").string();
        agent_summary_file_.open(path, std::ios::out | std::ios::trunc);
        if (!agent_summary_file_.is_open()) {
            is_valid_ = false;
            error_message_ = "Failed to open agent_summary.csv at " + path;
            return;
        }
    }
}

void SimulationLogger::write_headers() {
    if (config_.log_trades && trades_file_.is_open()) {
        trades_file_ << "timestamp,trade_id,symbol,price,quantity,buyer_agent_id,seller_agent_id,buyer_order_id,seller_order_id,aggressor_side,resting_order_id,incoming_order_id\n";
    }
    if (config_.log_orderbook && orderbook_file_.is_open()) {
        orderbook_file_ << "timestamp,symbol,best_bid,best_bid_qty,best_ask,best_ask_qty,mid_price,spread,bid_depth_1_price,bid_depth_1_qty,ask_depth_1_price,ask_depth_1_qty\n";
    }
    if (config_.log_order_events && order_events_file_.is_open()) {
        order_events_file_ << "timestamp,event_id,event_type,order_id,agent_id,side,order_type,price,quantity,remaining_quantity,reason\n";
    }
    if (config_.log_agent_summary && agent_summary_file_.is_open()) {
        agent_summary_file_ << "agent_id,agent_type,starting_cash,ending_cash,starting_position,ending_position,orders_submitted,orders_executed,orders_cancelled\n";
    }
}

void SimulationLogger::close_streams() {
    if (trades_file_.is_open()) {
        trades_file_.close();
    }
    if (orderbook_file_.is_open()) {
        orderbook_file_.close();
    }
    if (order_events_file_.is_open()) {
        order_events_file_.close();
    }
    if (agent_summary_file_.is_open()) {
        agent_summary_file_.close();
    }
}

void SimulationLogger::log_trade(
    SimTime timestamp,
    const std::string& symbol,
    Price price,
    Quantity quantity,
    AgentId buyer_agent_id,
    AgentId seller_agent_id,
    OrderId buyer_order_id,
    OrderId seller_order_id,
    const std::string& aggressor_side,
    OrderId resting_order_id,
    OrderId incoming_order_id
) {
    if (!is_valid_ || !config_.log_trades || !trades_file_.is_open()) {
        return;
    }

    ++total_trades_;
    total_volume_ += quantity;

    trades_file_ << timestamp << ','
                 << total_trades_ << ','
                 << symbol << ','
                 << price << ','
                 << quantity << ','
                 << buyer_agent_id << ','
                 << seller_agent_id << ','
                 << buyer_order_id << ','
                 << seller_order_id << ','
                 << aggressor_side << ','
                 << resting_order_id << ','
                 << incoming_order_id << '\n';
}

void SimulationLogger::log_orderbook_snapshot(
    SimTime timestamp,
    const std::string& symbol,
    std::optional<Price> best_bid,
    Quantity best_bid_qty,
    std::optional<Price> best_ask,
    Quantity best_ask_qty,
    std::optional<Price> bid_depth_1_price,
    Quantity bid_depth_1_qty,
    std::optional<Price> ask_depth_1_price,
    Quantity ask_depth_1_qty
) {
    if (!is_valid_ || !config_.log_orderbook || !orderbook_file_.is_open()) {
        return;
    }

    ++total_snapshots_;

    std::string best_bid_str = best_bid.has_value() ? std::to_string(*best_bid) : "";
    std::string best_ask_str = best_ask.has_value() ? std::to_string(*best_ask) : "";
    std::string mid_str = "";
    std::string spread_str = "";

    if (best_bid.has_value() && best_ask.has_value()) {
        double mid = (static_cast<double>(*best_bid) + static_cast<double>(*best_ask)) / 2.0;
        std::ostringstream ss;
        ss << mid;
        mid_str = ss.str();
        spread_str = std::to_string(*best_ask - *best_bid);
    }

    std::string b_d1_p_str = bid_depth_1_price.has_value() ? std::to_string(*bid_depth_1_price) : "";
    std::string a_d1_p_str = ask_depth_1_price.has_value() ? std::to_string(*ask_depth_1_price) : "";

    orderbook_file_ << timestamp << ','
                    << symbol << ','
                    << best_bid_str << ','
                    << best_bid_qty << ','
                    << best_ask_str << ','
                    << best_ask_qty << ','
                    << mid_str << ','
                    << spread_str << ','
                    << b_d1_p_str << ','
                    << bid_depth_1_qty << ','
                    << a_d1_p_str << ','
                    << ask_depth_1_qty << '\n';
}

void SimulationLogger::log_order_event(
    SimTime timestamp,
    const std::string& event_type,
    OrderId order_id,
    AgentId agent_id,
    std::optional<Side> side,
    std::optional<OrderType> order_type,
    Price price,
    Quantity quantity,
    Quantity remaining_quantity,
    const std::string& reason
) {
    if (!is_valid_ || !config_.log_order_events || !order_events_file_.is_open()) {
        return;
    }

    ++total_order_events_;

    std::string side_str = "NONE";
    if (side.has_value()) {
        side_str = (*side == Side::BID) ? "BID" : "ASK";
    }

    std::string type_str = "LIMIT";
    if (order_type.has_value()) {
        type_str = (*order_type == OrderType::MARKET) ? "MARKET" : "LIMIT";
    }

    order_events_file_ << timestamp << ','
                       << total_order_events_ << ','
                       << event_type << ','
                       << order_id << ','
                       << agent_id << ','
                       << side_str << ','
                       << type_str << ','
                       << price << ','
                       << quantity << ','
                       << remaining_quantity << ','
                       << reason << '\n';
}

void SimulationLogger::record_agent_summary(const AgentSummaryRecord& record) {
    agent_summaries_.push_back(record);
    if (is_valid_ && config_.log_agent_summary && agent_summary_file_.is_open()) {
        agent_summary_file_ << record.agent_id << ','
                            << record.agent_type << ','
                            << record.starting_cash << ','
                            << record.ending_cash << ','
                            << record.starting_position << ','
                            << record.ending_position << ','
                            << record.orders_submitted << ','
                            << record.orders_executed << ','
                            << record.orders_cancelled << '\n';
        agent_summary_file_.flush();
    }
}

void SimulationLogger::finalize(SimTime end_time, const std::string& termination_status) {
    if (finalized_) {
        return;
    }
    finalized_ = true;

    if (!is_valid_) {
        return;
    }

    if (trades_file_.is_open()) trades_file_.flush();
    if (orderbook_file_.is_open()) orderbook_file_.flush();
    if (order_events_file_.is_open()) order_events_file_.flush();
    if (agent_summary_file_.is_open()) agent_summary_file_.flush();

    auto meta_path = (std::filesystem::path(run_dir_) / "metadata.csv").string();
    std::ofstream meta_file(meta_path, std::ios::out | std::ios::trunc);
    if (meta_file.is_open()) {
        meta_file << "key,value\n";
        meta_file << "run_id," << config_.run_id << "\n";
        meta_file << "seed," << config_.seed << "\n";
        meta_file << "config_id," << config_.config_id << "\n";
        meta_file << "simulator_version," << config_.simulator_version << "\n";
        meta_file << "schema_version," << config_.schema_version << "\n";
        meta_file << "symbol," << config_.symbol << "\n";
        meta_file << "tick_size," << config_.tick_size << "\n";
        meta_file << "start_time," << config_.start_time << "\n";
        meta_file << "stop_time," << config_.stop_time << "\n";
        meta_file << "end_time," << end_time << "\n";
        meta_file << "termination_status," << termination_status << "\n";
        meta_file << "agent_count," << config_.agent_count << "\n";
        meta_file << "agent_counts_by_type," << config_.agent_counts_by_type << "\n";
        meta_file << "total_trades," << total_trades_ << "\n";
        meta_file << "total_volume," << total_volume_ << "\n";
        meta_file << "total_order_events," << total_order_events_ << "\n";
        meta_file << "total_snapshots," << total_snapshots_ << "\n";
        meta_file.close();
    }

    close_streams();
}

} // namespace abides
