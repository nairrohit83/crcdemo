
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

#include <iostream>
#include <set>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <chrono>

#include <websocketpp/config/asio_no_tls.hpp>
#include <websocketpp/server.hpp>

#include "simulation.hpp"
#include "nlohmann/json.hpp"

// Define types for convenience
typedef websocketpp::server<websocketpp::config::asio> server;
using websocketpp::connection_hdl;
using websocketpp::lib::bind;
using websocketpp::lib::placeholders::_1;
using websocketpp::lib::placeholders::_2;
using json = nlohmann::json;

// --- Global State for the Server ---
std::set<connection_hdl, std::owner_less<connection_hdl>> g_connections;
std::mutex g_connection_mutex;
bool g_simulation_running = false;
std::mutex g_sim_mutex;
Simulation g_simulation;

// Thread-safe queue for commands from WebSocket to simulation thread
std::queue<json> g_command_queue;
std::mutex g_command_queue_mutex;
std::condition_variable g_command_queue_cv;

// Helper: Ensure a string is valid UTF-8, replacing invalid bytes with U+FFFD
std::string make_utf8_safe(const std::string &s)
{
    std::string out;
    size_t i = 0;
    while (i < s.size())
    {
        unsigned char c = s[i];
        if (c < 128)
        {
            out += c;
            ++i;
        }
        else
        {
            // Try to detect valid UTF-8 multibyte sequence
            if ((c & 0xE0) == 0xC0 && i + 1 < s.size() && (s[i + 1] & 0xC0) == 0x80)
            {
                out += c;
                out += s[i + 1];
                i += 2;
            }
            else if ((c & 0xF0) == 0xE0 && i + 2 < s.size() && (s[i + 1] & 0xC0) == 0x80 && (s[i + 2] & 0xC0) == 0x80)
            {
                out += c;
                out += s[i + 1];
                out += s[i + 2];
                i += 3;
            }
            else
            {
                out += "\xEF\xBF\xBD"; // UTF-8 replacement character
                ++i;
            }
        }
    }
    return out;
}

// Helper: Recursively sanitize all string fields in a json object
json sanitize_json_strings(const json &j)
{
    if (j.is_string())
    {
        return make_utf8_safe(j.get<std::string>());
    }
    else if (j.is_object())
    {
        json out = json::object();
        for (auto it = j.begin(); it != j.end(); ++it)
        {
            out[it.key()] = sanitize_json_strings(it.value());
        }
        return out;
    }
    else if (j.is_array())
    {
        json out = json::array();
        for (auto &el : j)
        {
            out.push_back(sanitize_json_strings(el));
        }
        return out;
    }
    else
    {
        return j;
    }
}
// --- WebSocket Event Handlers ---

void on_open(server *s, connection_hdl hdl)
{
    std::lock_guard<std::mutex> lock(g_connection_mutex);
    g_connections.insert(hdl);
    std::cout << "Client connected" << std::endl;

    // On new client connection, clear all summary stats to avoid stale values
    {
        std::lock_guard<std::mutex> sim_lock(g_sim_mutex);
        g_simulation.clear_all_summary_stats();
    }
    // Send initial state to the new client
    json config_msg = {
        {"type", "update_config"},
        {"payload", {{"message", g_simulation.config.message}, {"algorithm", g_simulation.config.algorithm}, {"error_model", g_simulation.config.error_model}, {"error_rate", g_simulation.config.error_rate}}}};
    s->send(hdl, config_msg.dump(), websocketpp::frame::opcode::text);
}

void on_close(server * /*s*/, connection_hdl hdl)
{
    std::lock_guard<std::mutex> lock(g_connection_mutex);
    g_connections.erase(hdl);
    std::cout << "Client disconnected. Remaining clients: " << g_connections.size() << std::endl;

    // If no clients remain, stop simulation and reset state
    if (g_connections.empty())
    {
        std::lock_guard<std::mutex> sim_lock(g_sim_mutex);
        g_simulation_running = false;
        g_simulation.reset();
        std::cout << "All clients disconnected. Simulation stopped and state reset." << std::endl;
    }
}

void on_message(server *s, connection_hdl hdl, server::message_ptr msg)
{
    std::cout << "BACKEND: on_message called, payload: " << msg->get_payload() << std::endl;
    try
    {
        auto j = json::parse(msg->get_payload());
        std::lock_guard<std::mutex> lock(g_command_queue_mutex);
        g_command_queue.push(j);
        g_command_queue_cv.notify_one();
    }
    catch (json::parse_error &e)
    {
        std::cerr << "JSON parse error: " << e.what() << std::endl;
        // Send error message to frontend
        json error_msg = {
            {"type", "error"},
            {"payload", {{"message", "Malformed JSON received"}, {"details", e.what()}}}};
        s->send(hdl, error_msg.dump(), websocketpp::frame::opcode::text);
    }
}

// --- Simulation Thread Logic ---

void simulation_thread_func(server *s)
{
    while (true)
    {
        // 1. Always process all commands in the queue, regardless of running state
        {
            std::unique_lock<std::mutex> lock(g_command_queue_mutex);
            while (!g_command_queue.empty())
            {
                json cmd = g_command_queue.front();
                g_command_queue.pop();
                lock.unlock(); // Unlock while processing

                std::string type = cmd.value("type", "");
                if (type == "start_simulation" || type == "start")
                {
                    std::lock_guard<std::mutex> sim_lock(g_sim_mutex);
                    g_simulation_running = true;
                }
                else if (type == "stop_simulation" || type == "stop")
                {
                    std::lock_guard<std::mutex> sim_lock(g_sim_mutex);
                    g_simulation_running = false;
                }
                else if (type == "reset_stats")
                {
                    // Reset all stats and all summary, do NOT stop simulation
                    g_simulation.reset();
                    g_simulation.clear_all_summary_stats();
                    json reset_msg = {{"type", "reset_ack"}};
                    std::lock_guard<std::mutex> conn_lock(g_connection_mutex);
                    for (auto const &hdl : g_connections)
                    {
                        s->send(hdl, reset_msg.dump(), websocketpp::frame::opcode::text);
                    }
                }
                else if (type == "update_config")
                {
                    json payload = cmd["payload"];
                    g_simulation.config.message = payload.value("message", g_simulation.config.message);
                    g_simulation.config.algorithm = payload.value("algorithm", g_simulation.config.algorithm);
                    g_simulation.config.error_model = payload.value("error_model", g_simulation.config.error_model);
                    g_simulation.config.error_rate = payload.value("error_rate", g_simulation.config.error_rate);
                    // Reset summary for this (algorithm, error_model) pair
                    g_simulation.reset_summary_for_current_config();
                }
                lock.lock(); // Re-lock to check queue condition
            }
        }

        // 2. If running, generate and send frames
        bool running;
        {
            std::lock_guard<std::mutex> lock(g_sim_mutex);
            running = g_simulation_running;
        }
        if (running)
        {
            // Always include the full summary in the update
            json result = sanitize_json_strings(g_simulation.run_cycle());
            result["summary"] = g_simulation.get_stats_summary_json();
            try
            {
                json update_msg = {{"type", "update"}, {"payload", result}};
                std::lock_guard<std::mutex> lock(g_connection_mutex);
                for (auto const &hdl : g_connections)
                {
                    s->send(hdl, update_msg.dump(), websocketpp::frame::opcode::text);
                }
            }
            catch (const std::exception &ex)
            {
                // Try to include as much info as possible in error frame
                json error_payload = {
                    {"message", "Exception during update message serialization"},
                    {"details", ex.what()},
                    {"payload", result}
                };
                json error_msg = {
                    {"type", "error"},
                    {"payload", error_payload}};
                std::lock_guard<std::mutex> lock(g_connection_mutex);
                for (auto const &hdl : g_connections)
                {
                    s->send(hdl, error_msg.dump(), websocketpp::frame::opcode::text);
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        else
        {
            // If not running, wait for a command to start or any new command
            std::unique_lock<std::mutex> lock(g_command_queue_mutex);
            g_command_queue_cv.wait(lock, []
                                    { return !g_command_queue.empty() || g_simulation_running; });
        }
    }
}

// --- Main Application Entry Point ---

int main()
{
    server crc_server;

    try
    {
        // Set logging settings
        crc_server.set_access_channels(websocketpp::log::alevel::none);
        crc_server.clear_access_channels(websocketpp::log::alevel::frame_payload);

        // Initialize Asio
        crc_server.init_asio();

        // Register our message handler
        crc_server.set_open_handler(bind(&on_open, &crc_server, ::_1));
        crc_server.set_close_handler(bind(&on_close, &crc_server, ::_1));
        crc_server.set_message_handler(bind(&on_message, &crc_server, ::_1, ::_2));

        // Listen on port 9002
        crc_server.listen(9002);

        // Start the server accept loop
        crc_server.start_accept();

        std::cout << "Server listening on port 9002" << std::endl;

        // Start the simulation thread
        std::thread sim_thread(simulation_thread_func, &crc_server);

        // Start the ASIO io_service run loop
        crc_server.run();

        sim_thread.join();
    }
    catch (websocketpp::exception const &e)
    {
        std::cout << e.what() << std::endl;
    }
    catch (...)
    {
        std::cout << "other exception" << std::endl;
    }

    return 0;
}