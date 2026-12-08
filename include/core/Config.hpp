#pragma once
#include <string>
#include <vector>
#include <cstdint>

namespace abides {

// Core representation of an agent configuration
struct AgentConfig {
    uint32_t id;
    std::string type; // e.g., "ValueAgent", "ExchangeAgent"
    std::string name;
    // Further structured fields can be parsed into here by the Config Adapter
};

// Strongly typed configuration that the SimulationBuilder consumes.
// This enforces the boundary: JSON/YAML/CLI -> Config Adapter -> SimulationConfig -> Core
struct SimulationConfig {
    uint64_t start_time;
    uint64_t end_time;
    uint64_t seed;
    std::vector<AgentConfig> agents;
    // Additional parameters such as market rules, tick sizes, etc.
};

} // namespace abides
