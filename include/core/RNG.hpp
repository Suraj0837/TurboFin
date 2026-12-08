#pragma once
#include <random>
#include <cstdint>

namespace abides {

class RandomGenerator {
public:
    // Initializes the generator with a given seed to ensure deterministic outputs.
    explicit RandomGenerator(uint64_t seed);

    // Disable copy for safety to avoid accidental identical streams
    RandomGenerator(const RandomGenerator&) = delete;
    RandomGenerator& operator=(const RandomGenerator&) = delete;

    // Allow move
    RandomGenerator(RandomGenerator&&) = default;
    RandomGenerator& operator=(RandomGenerator&&) = default;

    // Draws a float from Uniform[0.0, 1.0)
    double uniform();

    // Draws a float from Normal(mean, std_dev)
    double normal(double mean, double std_dev);

    // Draws an exponential distribution used for inter-arrival times
    double exponential(double lambda);

    // Draws an integer from Uniform[min, max]
    int64_t uniform_int(int64_t min, int64_t max);

private:
    std::mt19937_64 engine_;
};

} // namespace abides
