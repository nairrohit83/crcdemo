// MIT License
// Author: Rohit Nair
// Simple test harness for Simulation backend (binary/base64 inspector)
#include <iostream>
#include <vector>
#include <string>
#include <cassert>
#include "../src/simulation.hpp"

void print_hex(const std::vector<uint8_t>& data) {
    for (uint8_t b : data) std::cout << std::hex << (int)b << " ";
    std::cout << std::dec << std::endl;
}

void test_error_model(const std::string& error_model) {
    Simulation sim;
    sim.config.message = "Hello, CRC! This is a test.";
    sim.config.algorithm = "crc32";
    sim.config.error_model = error_model;
    sim.config.error_rate = 1; // Always inject error

    std::cout << "\n--- Testing error model: " << error_model << " ---\n";
    for (int i = 0; i < 5; ++i) {
        auto result = sim.run_cycle();
        auto inspector = result["inspector"];
        std::string orig_b64 = inspector["original"];
        std::string trans_b64 = inspector["transmitted"];
        std::string recv_b64 = inspector["received"];
        std::cout << "Frame " << (i+1) << ":\n";
        std::cout << "  original (b64):     " << orig_b64 << "\n";
        std::cout << "  transmitted (b64):  " << trans_b64 << "\n";
        std::cout << "  received (b64):     " << recv_b64 << "\n";
    }
    // Print summary stats for this error model after all frames
    std::cout << "[Test] Summary stats for algorithm 'crc32', error model '" << error_model << "':\n";
    std::cout << sim.get_stats_summary_json().dump(2) << std::endl;
}

int main() {
    std::vector<std::string> error_models = {
        "single_bit_flip", "burst_error", "truncated_frame", "giant_frame"
    };
    for (const auto& model : error_models) {
        test_error_model(model);
    }
    std::cout << "\nAll backend simulation tests completed.\n";
    return 0;
}
