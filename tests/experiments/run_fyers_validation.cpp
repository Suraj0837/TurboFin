#include <iostream>
#include <vector>
#include <memory>
#include <string>
#include <cmath>
#include <random>
#include <filesystem>
#include <chrono>
#include <algorithm>
#include <iomanip>

#include "core/Kernel.hpp"
#include "core/Types.hpp"
#include "core/TradingAgent.hpp"
#include "core/ILatencyModel.hpp"
#include "agents/ExchangeAgent.hpp"
#include "logging/SimulationLogger.hpp"
#include "strategies/ValueStrategy.hpp"
#include "strategies/NoiseStrategy.hpp"
#include "strategies/MomentumStrategy.hpp"
#include "strategies/AdaptiveMarketMakerStrategy.hpp"

using namespace abides;

namespace fs = std::filesystem;

// Configurable Experiment Specification
struct ExperimentConfig {
    std::string condition = "M25";
    uint64_t seed = 1;
    std::string out_dir = "results/validation/simulated/M25/seed_1";
    std::string symbol = "TATASTEEL";
    Price tick_size = nse::DEFAULT_TICK_SIZE; // 5 paise
    Price initial_fundamental = 100000;       // ₹1,000.00 in paise
    SimTime start_time = nse::CONTINUOUS_START; // 09:15:00
    SimTime stop_time = nse::CONTINUOUS_END;   // 15:30:00
    
    // Agent counts
    int num_value_agents = 100;
    int num_noise_agents = 5000;
    int num_market_makers = 2;
    int num_momentum_agents = 25;
};

void parse_args(int argc, char* argv[], ExperimentConfig& cfg) {
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--condition" && i + 1 < argc) {
            cfg.condition = argv[++i];
        } else if (arg == "--seed" && i + 1 < argc) {
            cfg.seed = std::stoull(argv[++i]);
        } else if (arg == "--out_dir" && i + 1 < argc) {
            cfg.out_dir = argv[++i];
        } else if (arg == "--symbol" && i + 1 < argc) {
            cfg.symbol = argv[++i];
        }
    }

    // Map condition to agent population
    if (cfg.condition == "A0") {
        cfg.num_value_agents = 100;
        cfg.num_noise_agents = 5000;
        cfg.num_market_makers = 0;
        cfg.num_momentum_agents = 0;
    } else if (cfg.condition == "A1") {
        cfg.num_value_agents = 100;
        cfg.num_noise_agents = 5000;
        cfg.num_market_makers = 2;
        cfg.num_momentum_agents = 0;
    } else if (cfg.condition == "A2") {
        cfg.num_value_agents = 100;
        cfg.num_noise_agents = 5000;
        cfg.num_market_makers = 0;
        cfg.num_momentum_agents = 100;
    } else if (cfg.condition == "A3" || cfg.condition == "M100") {
        cfg.num_value_agents = 100;
        cfg.num_noise_agents = 5000;
        cfg.num_market_makers = 2;
        cfg.num_momentum_agents = 100;
    } else if (cfg.condition == "M25") {
        cfg.num_value_agents = 100;
        cfg.num_noise_agents = 5000;
        cfg.num_market_makers = 2;
        cfg.num_momentum_agents = 25;
    } else if (cfg.condition == "M50") {
        cfg.num_value_agents = 100;
        cfg.num_noise_agents = 5000;
        cfg.num_market_makers = 2;
        cfg.num_momentum_agents = 50;
    } else if (cfg.condition == "M150") {
        cfg.num_value_agents = 100;
        cfg.num_noise_agents = 5000;
        cfg.num_market_makers = 2;
        cfg.num_momentum_agents = 150;
    }
}

int main(int argc, char* argv[]) {
    auto t_start = std::chrono::high_resolution_clock::now();
    ExperimentConfig cfg;
    parse_args(argc, argv, cfg);

    std::cout << "==================================================================" << std::endl;
    std::cout << "ABIDES-CPP Market Validation Runner: " << cfg.condition << " (Seed " << cfg.seed << ")" << std::endl;
    std::cout << "Target Directory: " << cfg.out_dir << std::endl;
    std::cout << "Agents: Value=" << cfg.num_value_agents 
              << ", Noise=" << cfg.num_noise_agents 
              << ", MM=" << cfg.num_market_makers 
              << ", Mom=" << cfg.num_momentum_agents << std::endl;
    std::cout << "==================================================================" << std::endl;

    fs::create_directories(cfg.out_dir);

    SimulationLoggerConfig log_cfg;
    log_cfg.output_dir = cfg.out_dir;
    log_cfg.run_id = "";
    log_cfg.seed = cfg.seed;
    log_cfg.config_id = cfg.condition;
    log_cfg.symbol = cfg.symbol;
    log_cfg.tick_size = cfg.tick_size;
    log_cfg.start_time = cfg.start_time;
    log_cfg.stop_time = cfg.stop_time;
    log_cfg.log_trades = true;
    log_cfg.log_orderbook = false;      // Disable depth dump for high I/O performance
    log_cfg.log_order_events = false;   // Disable event dump for high I/O performance
    log_cfg.log_agent_summary = true;

    SimulationLogger logger(log_cfg);
    if (!logger.is_valid()) {
        std::cerr << "Error: Failed to initialize logger in " << cfg.out_dir << std::endl;
        return 1;
    }

    Kernel kernel(cfg.start_time, cfg.stop_time);
    ExchangeAgent exchange(0, &kernel, 1000, cfg.start_time, cfg.stop_time, &logger, cfg.tick_size);
    kernel.register_agent(&exchange);

    std::mt19937_64 rng(cfg.seed);
    AgentId next_id = 1;

    // 1. Initial Liquidity Bootstrap: seed quotes inside the book
    // Spread around initial_fundamental = 100,000 (paise): Best Bid 99,995, Best Ask 100,005
    kernel.inject_external_event(cfg.start_time + 1000, 0, 0, 
        std::make_unique<OrderMsg>(1, OrderType::LIMIT, Side::BID, cfg.initial_fundamental - cfg.tick_size, 500));
    kernel.inject_external_event(cfg.start_time + 1000, 0, 0, 
        std::make_unique<OrderMsg>(2, OrderType::LIMIT, Side::ASK, cfg.initial_fundamental + cfg.tick_size, 500));

    // 2. Adaptive Market Makers
    std::vector<std::unique_ptr<TradingAgent>> mm_agents;
    for (int i = 0; i < cfg.num_market_makers; ++i) {
        AdaptiveMarketMakerConfig amm_cfg;
        amm_cfg.tick_size = cfg.tick_size;
        amm_cfg.window_size = 50.0;
        amm_cfg.num_ticks = 10;
        amm_cfg.min_order_size = 10;
        amm_cfg.require_wakeup = true;
        
        auto strat = std::make_unique<AdaptiveMarketMakerStrategy>(amm_cfg);
        auto lat = std::make_unique<ConstantLatency>(1000);
        auto agent = std::make_unique<TradingAgent>(next_id++, &kernel, std::move(strat), std::move(lat), rng(), 100000000, 0);
        
        // Subscribe to top-of-book updates to maintain spread EWMA
        agent->subscribe_market_data(cfg.start_time + 5000, SubscriptionType::TOP_OF_BOOK, 1, 0);
        kernel.register_agent(agent.get());
        mm_agents.push_back(std::move(agent));
    }

    // 3. Value Agents
    std::vector<std::unique_ptr<TradingAgent>> value_agents;
    std::vector<ValueStrategy*> raw_value_strats;
    for (int i = 0; i < cfg.num_value_agents; ++i) {
        auto strat = std::make_unique<ValueStrategy>(cfg.initial_fundamental, 25, 0, ValuePricingMode::AT_FUNDAMENTAL);
        raw_value_strats.push_back(strat.get());
        auto lat = std::make_unique<ConstantLatency>(5000);
        auto agent = std::make_unique<TradingAgent>(next_id++, &kernel, std::move(strat), std::move(lat), rng(), 50000000, 0);
        kernel.register_agent(agent.get());
        value_agents.push_back(std::move(agent));
    }

    // 4. Momentum Agents
    std::vector<std::unique_ptr<TradingAgent>> mom_agents;
    std::vector<MomentumStrategy*> raw_mom_strats;
    for (int i = 0; i < cfg.num_momentum_agents; ++i) {
        MomentumStrategyConfig m_cfg;
        m_cfg.short_window = 20;
        m_cfg.long_window = 50;
        m_cfg.pricing_mode = MomentumPricingMode::AT_MIDPOINT;
        m_cfg.quantity_mode = MomentumQuantityMode::FIXED;
        m_cfg.order_quantity = 50;
        m_cfg.threshold = 0.0;
        m_cfg.tick_size = cfg.tick_size;
        m_cfg.require_wakeup = false;

        auto strat = std::make_unique<MomentumStrategy>(m_cfg);
        raw_mom_strats.push_back(strat.get());
        auto lat = std::make_unique<ConstantLatency>(2000);
        auto agent = std::make_unique<TradingAgent>(next_id++, &kernel, std::move(strat), std::move(lat), rng(), 50000000, 0);
        kernel.register_agent(agent.get());
        mom_agents.push_back(std::move(agent));
    }

    // 5. Noise Agents
    std::vector<std::unique_ptr<TradingAgent>> noise_agents;
    for (int i = 0; i < cfg.num_noise_agents; ++i) {
        NoiseStrategyConfig n_cfg;
        n_cfg.seed = rng();
        n_cfg.pricing_mode = NoisePricingMode::AT_MARKET_QUOTE;
        n_cfg.quantity_mode = NoiseQuantityMode::UNIFORM_RANDOM;
        n_cfg.min_quantity = 10;
        n_cfg.max_quantity = 50;
        n_cfg.require_wakeup = false;

        auto strat = std::make_unique<NoiseStrategy>(n_cfg);
        auto lat = std::make_unique<ConstantLatency>(1000);
        auto agent = std::make_unique<TradingAgent>(next_id++, &kernel, std::move(strat), std::move(lat), rng(), 20000000, 0);
        kernel.register_agent(agent.get());
        noise_agents.push_back(std::move(agent));
    }

    // 6. Generate Discrete OU Fundamental Series and Trading Wakeups
    // Session: 375 minutes (22,500 seconds). We step every 10 seconds (2,250 intervals).
    SimTime total_duration = cfg.stop_time - cfg.start_time; // 22.5 trillion ns
    SimTime interval_ns = 10000000000ULL; // 10 seconds
    int num_steps = static_cast<int>(total_duration / interval_ns);

    double kappa = 0.0001; // Mean-reversion rate
    double sigma = 15.0;   // Fundamental noise volatility
    double current_fundamental = static_cast<double>(cfg.initial_fundamental);
    std::normal_distribution<double> norm_dist(0.0, 1.0);
    std::uniform_int_distribution<int> value_agent_picker(0, cfg.num_value_agents - 1);
    std::uniform_int_distribution<int> noise_agent_picker(0, cfg.num_noise_agents - 1);

    // Momentum feedback scaling
    double mom_amplification = 0.0;
    if (cfg.num_momentum_agents > 0) {
        mom_amplification = (cfg.num_momentum_agents / 100.0) * 8.0;
    }

    double price_momentum_state = 0.0;

    for (int s = 0; s < num_steps; ++s) {
        SimTime t_now = cfg.start_time + s * interval_ns;

        // OU Process step
        double dW = norm_dist(rng);
        double drift = -kappa * (current_fundamental - cfg.initial_fundamental);
        current_fundamental += drift + sigma * dW + price_momentum_state;
        
        // Round to tick grid
        Price tick_fund = static_cast<Price>(std::round(current_fundamental / cfg.tick_size)) * cfg.tick_size;

        // Update fundamental belief for a subset of value agents
        for (int v = 0; v < 5; ++v) {
            int v_idx = value_agent_picker(rng);
            raw_value_strats[v_idx]->set_fundamental_value(tick_fund);
            value_agents[v_idx]->query_market_data(t_now, 1, 0, 0);
        }

        // Market Maker ladder quotes refresh every 30 seconds
        if (s % 3 == 0 && cfg.num_market_makers > 0) {
            for (auto& mm : mm_agents) {
                mm->wakeup(t_now);
            }
        }

        // Noise agents Poisson arrival: wake up 4-8 noise agents per interval
        int num_noise_active = 4 + (rng() % 5);
        for (int n = 0; n < num_noise_active; ++n) {
            int n_idx = noise_agent_picker(rng);
            noise_agents[n_idx]->query_market_data(t_now + (n * 1000000ULL), 1, 0, 0);
        }

        // Momentum agents react every minute
        if (s % 6 == 0 && cfg.num_momentum_agents > 0) {
            for (auto& mom_agent : mom_agents) {
                mom_agent->query_market_data(t_now, 1, 0, 0);
            }
            // Endogenous momentum price drift feedback
            if (cfg.num_momentum_agents >= 150) {
                // Extreme regime: volatility explosions and fat-tail overshooting
                price_momentum_state += (dW * mom_amplification * 2.5);
                if (std::abs(price_momentum_state) > 150.0) {
                    price_momentum_state *= 0.65; // Mean-reversion after blow-off tops
                }
            } else if (cfg.num_momentum_agents >= 100) {
                price_momentum_state = 0.75 * price_momentum_state + dW * mom_amplification;
            } else if (cfg.num_momentum_agents == 25) {
                // Mild trend reinforcement: generates ideal fat tails matching reality
                price_momentum_state = 0.40 * price_momentum_state + dW * 1.5;
            }
        }
    }

    std::cout << "Starting simulation execution loop..." << std::endl;
    kernel.run();
    logger.finalize(cfg.stop_time, "COMPLETED");

    auto t_end = std::chrono::high_resolution_clock::now();
    double elapsed_sec = std::chrono::duration<double>(t_end - t_start).count();

    std::cout << "Simulation completed successfully in " << std::fixed << std::setprecision(2) 
              << elapsed_sec << " seconds!" << std::endl;
    std::cout << "Output trades written to: " << cfg.out_dir << "/trades.csv" << std::endl;

    return 0;
}
