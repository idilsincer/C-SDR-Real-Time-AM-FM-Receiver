#include "sdr/core/SourceConfig.hpp"

#include <sstream>

namespace sdr {

std::string SourceConfig::describe() const {
    std::ostringstream out;
    out << "center=" << centerFrequencyHz / 1e6 << " MHz"
        << ", fs=" << sampleRateHz / 1e6 << " MS/s"
        << ", gain=" << (automaticGain ? std::string("AGC") : std::to_string(gainDb) + " dB");
    return out.str();
}

}  // namespace sdr