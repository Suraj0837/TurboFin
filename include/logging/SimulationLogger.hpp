#pragma once
#include <string>
#include <fstream>
#include <vector>
#include <memory>
#include <optional>
#include <filesystem>
#include <cstdint>
#include "core/Types.hpp"
#include "domain/Order.hpp"

namespace abides {

struct SimulationLoggerConfig {
    std::string output_dir = "logs";
    std::string run_id = "default";
    uint64_t seed = 0;
    std::string config_id = "DEFAULT";
    std::string simulator_version = "1.0.0-phase10";
    std::string schema_version = "1.0.0";
    std::string symbol = "ABM";
    int64_t tick_size = 5;
    SimTime start_time = 0;
    SimTime stop_time = 0;
    size_t agent_count = 0;
    std::string agent_counts_by_type = "";
    bool log_trades = true;
    bool log_orderbook = true;
    bool log_order_events = true;
    bool log_agent_summary = true;
};

struct AgentSummaryRecord {
    AgentId agent_id = 0;
    std::string agent_type = "";
    Cash starting_cash = 0;
    Cash ending_cash = 0;
    Quantity starting_position = 0;
    Quantity ending_position = 0;
    size_t orders_submitted = 0;
    size_t orders_executed = 0;
    size_t orders_cancelled = 0;
};

class SimulationLogger {
public:
    explicit SimulationLogger(SimulationLoggerConfig config);
    ~SimulationLogger();

    // Disable copy semantics
    SimulationLogger(const SimulationLogger&) = delete;
    SimulationLogger& operator=(const SimulationLogger&) = delete;

    // Enable move semantics
    SimulationLogger(SimulationLogger&&) noexcept;
    SimulationLogger& operator=(SimulationLogger&&) noexcept;

    // Validation & status
    bool is_valid() const noexcept { return is_valid_; }
    bool has_error() const noexcept { return !is_valid_ || !error_message_.empty(); }
    const std::string& get_error_message() const noexcept { return error_message_; }
    const std::string& get_run_dir() const noexcept { return run_dir_; }
    const SimulationLoggerConfig& get_config() const noexcept { return config_; }

    // Core Event Logging
    void log_trade(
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
    );

    void log_orderbook_snapshot(
        SimTime timestamp,
        const std::string& symbol,
        std::optional<Price> best_bid,
        Quantity best_bid_qty,
        std::optional<Price> best_ask,
        Quantity best_ask_qty,
        std::optional<Price> bid_depth_1_price = std::nullopt,
        Quantity bid_depth_1_qty = 0,
        std::optional<Price> ask_depth_1_price = std::nullopt,
        Quantity ask_depth_1_qty = 0
    );

    void log_order_event(
        SimTime timestamp,
        const std::string& event_type,
        OrderId order_id,
        AgentId agent_id,
        std::optional<Side> side,
        std::optional<OrderType> order_type,
        Price price,
        Quantity quantity,
        Quantity remaining_quantity,
        const std::string& reason = ""
    );

    void record_agent_summary(const AgentSummaryRecord& record);

    // Finalize simulation run: flushes files, writes metadata.csv and agent_summary.csv
    void finalize(SimTime end_time, const std::string& termination_status = "COMPLETED");

    // Metric accessors
    uint64_t get_total_trades() const noexcept { return total_trades_; }
    Quantity get_total_volume() const noexcept { return total_volume_; }
    uint64_t get_total_order_events() const noexcept { return total_order_events_; }
    uint64_t get_total_snapshots() const noexcept { return total_snapshots_; }

private:
    SimulationLoggerConfig config_;
    std::string run_dir_;
    bool is_valid_ = true;
    std::string error_message_;
    bool finalized_ = false;

    // File streams
    std::ofstream trades_file_;
    std::ofstream orderbook_file_;
    std::ofstream order_events_file_;
    std::ofstream agent_summary_file_;

    // Monotonic sequence counters
    uint64_t total_trades_ = 0;
    Quantity total_volume_ = 0;
    uint64_t total_order_events_ = 0;
    uint64_t total_snapshots_ = 0;

    std::vector<AgentSummaryRecord> agent_summaries_;

    void open_streams();
    void write_headers();
    void close_streams();
};

} // namespace abides
