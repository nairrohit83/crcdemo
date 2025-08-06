/*
 * MIT License
 *
 * Copyright (c) 2025 Rohit Nair
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 *
 * Author: Rohit Nair
 */
#pragma once

#include <string>
#include <vector>
#include <map>
#include <functional>
#include <cstdint>
#include <random>
#include <algorithm>
#include <chrono>

#include "checksums.hpp"     // Custom checksum algorithms
#include "nlohmann/json.hpp" // JSON library
#include "base64.hpp"        // Base64 encoding utility

using json = nlohmann::json;

// -----------------------------
// Simulation Configuration
// -----------------------------
// Holds user-configurable parameters for the simulation
struct SimConfig
{
    std::string message = "This is a short story about data transmission. In the world of networks, every bit counts. Errors can creep in from noise, faulty hardware, or cosmic rays. To guard against this, we use checksums.";
    std::string algorithm = "crc32";             // Which checksum algorithm to use
    std::string error_model = "single_bit_flip"; // Type of error to inject
    int error_rate = 10;                         // Inject error in 1 out of N frames
};

// -----------------------------
// Simulation Statistics
// -----------------------------
// Tracks counters for simulation outcomes
struct SimStats
{
    long sent = 0;       // Frames sent
    long injected = 0;   // Frames with error injected
    long received = 0;   // Frames received
    long detected = 0;   // Errors detected
    long undetected = 0; // Errors not detected
    long success = 0;    // Successful transmissions

    // Reset all counters to zero
    void reset()
    {
        sent = 0;
        injected = 0;
        received = 0;
        detected = 0;
        undetected = 0;
        success = 0;
    }
};

// -----------------------------
// Simulation Class
// -----------------------------
// Manages the simulation logic: frame creation, error injection, and checking
class Simulation
{
public:
    SimConfig config; // Current configuration
    SimStats stats;   // Current statistics
    // Persistent summary: stats_summary[algorithm][error_model] = SimStats
    std::map<std::string, std::map<std::string, SimStats>> stats_summary;

    // Reset simulation state for a new run
    void reset(bool reset_config = true)
    {
        stats.reset();
        if (reset_config)
        {
            config = SimConfig(); // Reset config to defaults
        }
    }

    // Map algorithm names to: (function pointer, FCS size in bytes)
    // The function takes a vector of bytes and returns the checksum as uint64_t
    const std::map<std::string, std::pair<std::function<uint64_t(const std::vector<uint8_t> &)>, size_t>> checksum_engines = {
        {"summation_8bit", {[](const std::vector<uint8_t> &d)
                            { return Checksums::summation_8bit(d); }, 1}},
        {"fletcher16", {[](const std::vector<uint8_t> &d)
                        { return Checksums::fletcher16(d); }, 2}},
        {"ip_header_checksum", {[](const std::vector<uint8_t> &d)
                                { return Checksums::ip_header_checksum(d); }, 2}},
        {"crc8_sae_j1850", {[](const std::vector<uint8_t> &d)
                            { return Checksums::crc8_sae_j1850(d); }, 1}},
        {"crc16_modbus", {[](const std::vector<uint8_t> &d)
                          { return Checksums::crc16_modbus(d); }, 2}},
        {"crc32", {[](const std::vector<uint8_t> &d)
                   { return Checksums::crc32_ethernet(d); }, 4}}};

    // Run a single simulation cycle: send, inject error, receive, and classify
    json run_cycle()
    {
        // --- SENDER ---
        auto sender_result = sender_component();
        auto &original_frame = std::get<0>(sender_result);
        auto &frame_data_for_fcs = std::get<1>(sender_result);
        auto &original_fcs_bytes = std::get<2>(sender_result);
        (void)original_fcs_bytes;
        stats.sent++;

        // --- ERROR INJECTION ---
        bool should_inject_error = (get_random(1, config.error_rate) == 1);
        std::vector<uint8_t> transmitted_frame;
        bool error_was_injected = false;
        if (should_inject_error)
        {
            auto error_result = error_injector_component(original_frame);
            transmitted_frame = error_result.first;
            error_was_injected = error_result.second;
        }
        else
        {
            transmitted_frame = original_frame;
        }
        if (error_was_injected)
        {
            stats.injected++;
        }

        // --- RECEIVER ---
        stats.received++;
        auto receiver_result = receiver_component(transmitted_frame);
        bool is_valid = std::get<0>(receiver_result);
        std::vector<uint8_t> received_data_part = std::get<2>(receiver_result);

        // --- CLASSIFY OUTCOME & LOG ---
        json log_entry;
        log_entry["id"] = stats.sent;
        if (error_was_injected)
        {
            if (!is_valid)
            {
                stats.detected++;
                log_entry["status"] = "detected";
                log_entry["message"] = "[Frame " + std::to_string(stats.sent) + "] Injected " + config.error_model + ". Algorithm correctly DETECTED the error.";
            }
            else
            {
                stats.undetected++;
                log_entry["status"] = "undetected";
                log_entry["message"] = "[Frame " + std::to_string(stats.sent) + "] Injected " + config.error_model + ". CRITICAL: Algorithm FAILED to detect the error.";
            }
        }
        else
        {
            if (is_valid)
            {
                stats.success++;
                log_entry["status"] = "success";
                log_entry["message"] = "[Frame " + std::to_string(stats.sent) + "] Frame transmitted successfully.";
            }
            else
            {
                stats.detected++;
                log_entry["status"] = "detected";
                log_entry["message"] = "[Frame " + std::to_string(stats.sent) + "] False Positive: No error injected, but checksum failed (likely due to truncation).";
            }
        }

        // --- Update persistent summary ---
        SimStats &summary_stats = stats_summary[config.algorithm][config.error_model];
        summary_stats.sent += 1;
        summary_stats.injected += (error_was_injected ? 1 : 0);
        summary_stats.received += 1;
        if (error_was_injected)
        {
            if (!is_valid)
                summary_stats.detected += 1;
            else
                summary_stats.undetected += 1;
        }
        else
        {
            if (is_valid)
                summary_stats.success += 1;
            else
                summary_stats.detected += 1;
        }

        // --- PACKAGE RESULTS ---
        json result;
        result["stats"] = {
            {"sent", stats.sent}, {"injected", stats.injected}, {"received", stats.received}, {"detected", stats.detected}, {"undetected", stats.undetected}, {"success", stats.success}};
        result["log"] = log_entry;

        // Inspector: send full frame (including header) as base64
        result["inspector"] = {
            {"original", base64_encode(frame_data_for_fcs)},
            {"transmitted", base64_encode(transmitted_frame)},
            {"received", base64_encode(received_data_part)}};

        // --- Add summary for all (algorithm, error_model) pairs ---
        result["summary"] = get_stats_summary_json();

        return result;
    }

    void reset_summary_for_current_config()
    {
        stats_summary[config.algorithm][config.error_model].reset();
    }

    // Serialize stats_summary to JSON
    json get_stats_summary_json() const
    {
        json out;
        for (const auto &alg_pair : stats_summary)
        {
            const std::string &alg = alg_pair.first;
            for (const auto &err_pair : alg_pair.second)
            {
                const std::string &err = err_pair.first;
                const SimStats &s = err_pair.second;
                out[alg][err] = {
                    {"sent", s.sent}, {"injected", s.injected}, {"received", s.received}, {"detected", s.detected}, {"undetected", s.undetected}, {"success", s.success}};
            }
        }
        return out;
    }

    // Clear all summary stats for all (algorithm, error_model) pairs
    void clear_all_summary_stats()
    {
        for (auto &alg_pair : stats_summary)
        {
            for (auto &err_pair : alg_pair.second)
            {
                err_pair.second.reset();
            }
        }
    }

private:
    // -----------------------------
    // SENDER COMPONENT
    // -----------------------------
    // Builds a frame: [MAC][MAC][Ethertype][Payload][FCS]
    // Returns: (full_frame, frame_data_for_fcs, fcs_bytes)
    std::tuple<std::vector<uint8_t>, std::vector<uint8_t>, std::vector<uint8_t>> sender_component()
    {
        // Select checksum function and FCS size
        auto it = checksum_engines.find(config.algorithm);
        if (it == checksum_engines.end())
        {
            it = checksum_engines.find("crc32"); // Default to crc32 if not found
        }
        auto &checksum_func = it->second.first;
        size_t fcs_size = it->second.second;

        // Ethernet frame fields
        std::vector<uint8_t> dest_mac = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
        std::vector<uint8_t> src_mac = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
        std::vector<uint8_t> ethertype = {0x08, 0x00};
        std::vector<uint8_t> payload(config.message.begin(), config.message.end());

        // Build frame data (without FCS)
        std::vector<uint8_t> frame_data_for_fcs;
        frame_data_for_fcs.insert(frame_data_for_fcs.end(), dest_mac.begin(), dest_mac.end());
        frame_data_for_fcs.insert(frame_data_for_fcs.end(), src_mac.begin(), src_mac.end());
        frame_data_for_fcs.insert(frame_data_for_fcs.end(), ethertype.begin(), ethertype.end());
        frame_data_for_fcs.insert(frame_data_for_fcs.end(), payload.begin(), payload.end());

        // Calculate FCS (checksum)
        uint64_t fcs = checksum_func(frame_data_for_fcs);
        std::vector<uint8_t> fcs_bytes(fcs_size);
        for (size_t i = 0; i < fcs_size; ++i)
        {
            fcs_bytes[i] = (fcs >> (8 * (fcs_size - 1 - i))) & 0xFF;
        }

        // Build full frame (data + FCS)
        std::vector<uint8_t> full_frame = frame_data_for_fcs;
        full_frame.insert(full_frame.end(), fcs_bytes.begin(), fcs_bytes.end());

        return std::make_tuple(full_frame, frame_data_for_fcs, fcs_bytes);
    }

    // -----------------------------
    // ERROR INJECTOR COMPONENT
    // -----------------------------
    // Modifies the frame according to the error model
    // Returns: (possibly corrupted frame, was error injected)
    std::pair<std::vector<uint8_t>, bool> error_injector_component(const std::vector<uint8_t> &frame)
    {
        if (frame.empty())
            return std::make_pair(frame, false);

        std::vector<uint8_t> corrupted_frame = frame;
        bool injected = true;

        if (config.error_model == "single_bit_flip")
        {
            // Flip a single random bit in the frame
            size_t byte_index = get_random(0, corrupted_frame.size() - 1);
            uint8_t bit_index = get_random(0, 7);
            corrupted_frame[byte_index] ^= (1 << bit_index);
        }
        else if (config.error_model == "burst_error")
        {
            // Flip a burst of bits
            if (corrupted_frame.size() < 2)
                return std::make_pair(frame, false);
            size_t start_index = get_random(0, corrupted_frame.size() - 2);
            int burst_length = get_random(2, 8);
            for (int i = 0; i < burst_length; ++i)
            {
                size_t byte_index = start_index + (i / 8);
                if (byte_index < corrupted_frame.size())
                {
                    uint8_t bit_index = i % 8;
                    corrupted_frame[byte_index] ^= (1 << bit_index);
                }
            }
        }
        else if (config.error_model == "truncated_frame")
        {
            // Truncate the frame to a random length
            if (corrupted_frame.size() > 10)
            {
                size_t trunc_len = get_random(10, corrupted_frame.size() - 1);
                corrupted_frame.resize(trunc_len);
            }
        }
        else if (config.error_model == "giant_frame")
        {
            // Add random bytes to the end of the frame
            for (int i = 0; i < 20; ++i)
            {
                corrupted_frame.push_back(get_random(0, 255));
            }
        }
        else
        {
            // Unknown error model: do not inject
            injected = false;
        }

        return std::make_pair(corrupted_frame, injected);
    }

    // -----------------------------
    // RECEIVER COMPONENT
    // -----------------------------
    // Checks the received frame for errors
    // Returns: (is_valid, data_part)
    std::tuple<bool, std::vector<uint8_t>, std::vector<uint8_t>> receiver_component(const std::vector<uint8_t> &frame)
    {
        // Select checksum function and FCS size
        auto it = checksum_engines.find(config.algorithm);
        if (it == checksum_engines.end())
        {
            it = checksum_engines.find("crc32");
        }
        auto &checksum_func = it->second.first;
        size_t fcs_size = it->second.second;

        // Frame must be at least as long as the FCS
        if (frame.size() < fcs_size)
        {
            return std::make_tuple(false, std::vector<uint8_t>(), std::vector<uint8_t>());
        }

        // Split frame into data and received FCS
        std::vector<uint8_t> data_part(frame.begin(), frame.end() - fcs_size);
        std::vector<uint8_t> received_fcs_bytes(frame.end() - fcs_size, frame.end());

        // Calculate FCS over data
        uint64_t calculated_fcs = checksum_func(data_part);
        std::vector<uint8_t> calculated_fcs_bytes(fcs_size);
        for (size_t i = 0; i < fcs_size; ++i)
        {
            calculated_fcs_bytes[i] = (calculated_fcs >> (8 * (fcs_size - 1 - i))) & 0xFF;
        }

        // Compare received and calculated FCS
        bool is_valid = (received_fcs_bytes == calculated_fcs_bytes);
        return std::make_tuple(is_valid, frame, data_part);
    }

    // -----------------------------
    // UTILITY: Random Number Generator
    // -----------------------------
    // Returns a random integer in [min, max]
    int get_random(int min, int max)
    {
        static std::mt19937 gen(std::chrono::high_resolution_clock::now().time_since_epoch().count());
        std::uniform_int_distribution<> distrib(min, max);
        return distrib(gen);
    }
};