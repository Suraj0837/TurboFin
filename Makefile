CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -Iinclude -O2

TESTS = test_phase1 test_phase2 test_phase3 test_phase4 test_phase5 test_phase6 \
        test_phase7a test_phase7b test_phase7c test_phase7d test_phase7e test_phase7f test_phase7g \
        test_phase8 test_phase9a test_phase9b test_phase9c test_phase9d \
        test_phase10 test_phase11 test_golden_trace

.PHONY: all simulator test clean

all: run_fyers_validation $(TESTS)

simulator: run_fyers_validation

test_phase1: tests/test_phase1.cpp src/core/RNG.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase2: tests/test_phase2.cpp src/core/Kernel.cpp src/core/RNG.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase3: tests/test_phase3.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/core/RNG.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase4: tests/test_phase4.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/core/RNG.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase5: tests/test_phase5.cpp src/domain/OrderBook.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase6: tests/test_phase6_exchange.cpp src/core/Kernel.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/logging/SimulationLogger.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase7a: tests/test_phase7a_lifecycle.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase7b: tests/test_phase7b_accounting.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase7c: tests/test_phase7c_correlation.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase7d: tests/test_phase7d_session.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase7e: tests/test_phase7e_market_data.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase7f: tests/test_phase7f_horizon.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase7g: tests/test_phase7g_integration.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase8: tests/test_phase8_rng.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase9a: tests/test_phase9a_value.cpp src/strategies/ValueStrategy.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase9b: tests/test_phase9b_noise.cpp src/strategies/NoiseStrategy.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase9c: tests/test_phase9c_momentum.cpp src/strategies/MomentumStrategy.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase9d: tests/test_phase9d_market_maker.cpp src/strategies/AdaptiveMarketMakerStrategy.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase10: tests/test_phase10_logging.cpp src/logging/SimulationLogger.cpp src/core/Kernel.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase10_san: tests/test_phase10_logging.cpp src/logging/SimulationLogger.cpp src/core/Kernel.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -g -o $@ $^

test_phase11: tests/test_phase11_nse_conformance.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp src/strategies/ValueStrategy.cpp src/strategies/NoiseStrategy.cpp src/strategies/MomentumStrategy.cpp src/strategies/AdaptiveMarketMakerStrategy.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test_phase11_san: tests/test_phase11_nse_conformance.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp src/strategies/ValueStrategy.cpp src/strategies/NoiseStrategy.cpp src/strategies/MomentumStrategy.cpp src/strategies/AdaptiveMarketMakerStrategy.cpp
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -g -o $@ $^

test_golden_trace: tests/test_golden_trace.cpp src/core/Kernel.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/logging/SimulationLogger.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

run_fyers_validation: tests/experiments/run_fyers_validation.cpp src/core/Kernel.cpp src/core/TradingAgent.cpp src/domain/OrderBook.cpp src/agents/ExchangeAgent.cpp src/core/RNG.cpp src/logging/SimulationLogger.cpp src/strategies/ValueStrategy.cpp src/strategies/NoiseStrategy.cpp src/strategies/MomentumStrategy.cpp src/strategies/AdaptiveMarketMakerStrategy.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^

test: $(TESTS)
	./test_phase1
	./test_phase2
	./test_phase3
	./test_phase4
	./test_phase5
	./test_phase6
	./test_phase7a
	./test_phase7b
	./test_phase7c
	./test_phase7d
	./test_phase7e
	./test_phase7f
	./test_phase7g
	./test_phase8
	./test_phase9a
	./test_phase9b
	./test_phase9c
	./test_phase9d
	./test_phase10
	./test_phase11
	./test_golden_trace

clean:
	rm -f $(TESTS) $(addsuffix .exe,$(TESTS)) \
	      test_phase10_san test_phase10_san.exe \
	      test_phase11_san test_phase11_san.exe \
	      run_fyers_validation run_fyers_validation.exe \
	      *.o
