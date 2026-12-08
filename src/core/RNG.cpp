#include "core/RNG.hpp"

namespace abides {

RandomGenerator::RandomGenerator(uint64_t seed) : engine_(seed) {}

double RandomGenerator::uniform() {
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    return dist(engine_);
}

double RandomGenerator::normal(double mean, double std_dev) {
    std::normal_distribution<double> dist(mean, std_dev);
    return dist(engine_);
}

double RandomGenerator::exponential(double lambda) {
    std::exponential_distribution<double> dist(lambda);
    return dist(engine_);
}

int64_t RandomGenerator::uniform_int(int64_t min, int64_t max) {
    std::uniform_int_distribution<int64_t> dist(min, max);
    return dist(engine_);
}

} // namespace abides
