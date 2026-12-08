#pragma once
#include "core/Types.hpp"
#include "core/RNG.hpp"

namespace abides {

class ILatencyModel {
public:
    virtual ~ILatencyModel() = default;
    
    // Calculate latency, strictly deterministic given the RNG state
    virtual SimTime get_latency(RandomGenerator& rng) = 0;
};

class ConstantLatency : public ILatencyModel {
public:
    explicit ConstantLatency(SimTime latency) : latency_(latency) {}
    
    SimTime get_latency(RandomGenerator&) override {
        return latency_;
    }
private:
    SimTime latency_;
};

class UniformLatency : public ILatencyModel {
public:
    UniformLatency(SimTime min_latency, SimTime max_latency) 
        : min_latency_(min_latency), max_latency_(max_latency) {}
        
    SimTime get_latency(RandomGenerator& rng) override {
        return static_cast<SimTime>(rng.uniform_int(min_latency_, max_latency_));
    }
private:
    SimTime min_latency_;
    SimTime max_latency_;
};

} // namespace abides
