#pragma once

#include <vector>
#include <string>
#include <cstdint>
#include <span>

namespace auragram {
namespace auth {

struct SrpAlgorithmParams {
    std::vector<uint8_t> salt1;
    std::vector<uint8_t> salt2;
    int32_t g;
    std::vector<uint8_t> p;
};

struct SrpInput {
    SrpAlgorithmParams algo;
    std::vector<uint8_t> srp_B;
    int64_t srp_id;
};

struct SrpResult {
    int64_t srp_id;
    std::vector<uint8_t> A;
    std::vector<uint8_t> M1;
};

class SrpCalculator {
public:
    static SrpResult calculate(const SrpInput& input, const std::string& password);
};

} // namespace auth
} // namespace auragram
