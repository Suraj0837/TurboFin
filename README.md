# Turbo — High-Performance C++17 Limit Order Book Market Simulator

**Turbo** is a standalone, deterministic, discrete-event Agent-Based Interactive Discrete Event Simulation (ABIDES-style) market simulator written in pure **C++17** with **zero external library dependencies**.

It models an NSE-conformant continuous trading limit order book (integer paise pricing, 5-paise statutory tick grid, nanosecond timestamps, FIFO price-time priority matching) driven by heterogeneous trading agents.

---

## Features

- **Zero External Dependencies**: Uses only the C++17 standard library (`g++` + `make`).
- **Deterministic Discrete-Event Kernel**: Nanosecond-resolution priority-queue event scheduler with seeded PRNG streams (`std::mt19937_64` / custom `RNG`) for bit-for-bit reproducible runs.
- **NSE-Conformant Exchange & Order Book**:
  - Continuous trading session (`09:15:00` to `15:30:00`, 375 minutes).
  - Integer-tick pricing (`Price` in paise, default tick size `5` paise = ₹0.05) to eliminate floating-point drift.
  - Strict FIFO price-time priority matching, limit/market orders, cancellations, replacements, and market data subscriptions (`TOP_OF_BOOK`, `DEPTH`).
- **Built-in Trading Strategies**:
  - `ValueStrategy` — fundamental-value mean-reverting traders.
  - `NoiseStrategy` — Poisson-arriving liquidity/noise traders.
  - `MomentumStrategy` — moving-average trend-following traders.
  - `AdaptiveMarketMakerStrategy` — spread-adaptive two-sided liquidity providers.
- **Structured CSV Logging**: Writes `trades.csv`, `metadata.csv`, `agent_summary.csv` (and optionally `orderbook.csv` and `order_events.csv`).

---

## Prerequisites

- A C++17-compatible compiler (`g++ >= 8` or `clang++`)
- `make`

No Python, Boost, CMake, or third-party packages are required.

---

## Quick Start

### 1. Build the Simulator

```bash
make simulator
# or directly:
make run_fyers_validation
```

### 2. Run a Simulation

```bash
./run_fyers_validation --condition M25 --seed 1 --out_dir results/run_1 --symbol TATASTEEL
```

This simulates a full 6.25-hour NSE continuous trading session (`09:15`–`15:30`) and writes outputs to `results/run_1/`.

### 3. Run the Full Test Suite

To compile and run all 21 unit, integration, NSE-conformance, and golden-trace tests:

```bash
make test
```

### 4. Clean Build Artifacts

```bash
make clean
```

---

## CLI Options (`run_fyers_validation`)

| Flag | Default | Description |
| :--- | :--- | :--- |
| `--condition` | `M25` | Preset agent-population regime (see table below). |
| `--seed` | `1` | 64-bit random seed for deterministic replay. |
| `--out_dir` | `results/validation/simulated/M25/seed_1` | Output directory for CSV logs (created automatically). |
| `--symbol` | `TATASTEEL` | Ticker symbol recorded in log metadata and trades. |

### Available Conditions

All conditions include **100 Value agents** and **5,000 Noise agents**, varying Market Makers (`MM`) and Momentum agents (`Mom`):

| Condition | Market Makers | Momentum Agents |
| :--- | :---: | :---: |
| `A0` | 0 | 0 |
| `A1` | 2 | 0 |
| `A2` | 0 | 100 |
| `A3` / `M100` | 2 | 100 |
| `M25` | 2 | 25 |
| `M50` | 2 | 50 |
| `M150` | 2 | 150 |

---

## Output Files

Running `run_fyers_validation` writes the following files into `--out_dir`:

- **`trades.csv`** — Executed trades:
  `timestamp,trade_id,symbol,price,quantity,buyer_agent_id,seller_agent_id,buyer_order_id,seller_order_id,aggressor_side,resting_order_id,incoming_order_id`
- **`metadata.csv`** — Run configuration, seed, symbol, tick size, start/stop timestamps, total trades, total volume, and termination status.
- **`agent_summary.csv`** — Per-agent starting/ending cash, position, and order counts (when recorded).

*(Note: `SimulationLogger` also supports `orderbook.csv` and `order_events.csv` when `log_orderbook` / `log_order_events` are enabled in `SimulationLoggerConfig`.)*

---

## Project Structure

```text
turbo/
├── Makefile                  # Build targets for simulator and test suites
├── README.md                 # Documentation and usage guide
├── include/
│   ├── agents/               # ExchangeAgent
│   ├── core/                 # Kernel, Agent, TradingAgent, Types, Event, Message, RNG, Latency, StrategyIO
│   ├── domain/               # Order, PriceLevel, OrderBook
│   ├── logging/              # SimulationLogger
│   └── strategies/           # Value, Noise, Momentum, AdaptiveMarketMaker strategies
├── src/
│   ├── agents/               # ExchangeAgent implementation
│   ├── core/                 # Kernel, TradingAgent, RNG implementations
│   ├── domain/               # OrderBook implementation
│   ├── logging/              # SimulationLogger implementation
│   └── strategies/           # Strategy implementations
└── tests/
    ├── test_phase1.cpp ... test_phase11_nse_conformance.cpp
    ├── test_golden_trace.cpp # Deterministic golden-trace verification
    └── experiments/
        └── run_fyers_validation.cpp  # Main CLI market simulation runner
```

---

## Writing a Custom Simulation

Link your own driver `.cpp` file against the core sources in `src/` with `-std=c++17 -Iinclude -O2`. See [`tests/experiments/run_fyers_validation.cpp`](tests/experiments/run_fyers_validation.cpp) for a complete example showing how to configure `Kernel`, `ExchangeAgent`, `SimulationLogger`, and custom `TradingAgent` populations.

---

## Sanitizer Checks (Optional)

AddressSanitizer and UndefinedBehaviorSanitizer builds are included for key suites:

```bash
make test_phase10_san && ./test_phase10_san
make test_phase11_san && ./test_phase11_san
```
