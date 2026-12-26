#include "server.h"
#include "kmp/config.h"
#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <csignal>
#include <iostream>
#include <atomic>
#include <thread>
#include <chrono>
#ifdef _WIN32
#include <Windows.h>
#else
#include <cerrno>
#include <poll.h>
#include <unistd.h>
#endif

static std::atomic<bool> g_running{true};

static_assert(std::atomic<bool>::is_always_lock_free, "Signal flag must be lock-free");

void SignalHandler(int) {
    // Logging and locks are unsafe in a signal handler.
    g_running.store(false, std::memory_order_relaxed);
}

static void HandleCommand(kmp::GameServer& server, const std::string& line) {
    if (line == "stop" || line == "quit" || line == "exit") {
        g_running = false;
    } else if (line == "help") {
        std::cout << "Commands:" << std::endl;
        std::cout << "  status  - Show server status" << std::endl;
        std::cout << "  players - List connected players" << std::endl;
        std::cout << "  kick <id> - Kick a player" << std::endl;
        std::cout << "  say <msg> - Broadcast system message" << std::endl;
        std::cout << "  save    - Save world state" << std::endl;
        std::cout << "  stop    - Shutdown server" << std::endl;
    } else if (line == "status") {
        server.PrintStatus();
    } else if (line == "players") {
        server.PrintPlayers();
    } else if (line == "save") {
        server.SaveWorld();
    } else if (line.substr(0, 4) == "say ") {
        server.BroadcastSystemMessage(line.substr(4));
    } else if (line.substr(0, 5) == "kick ") {
        try {
            uint32_t id = std::stoul(line.substr(5));
            server.KickPlayer(id, "Kicked by admin");
        } catch (...) {
            std::cout << "Usage: kick <player_id>" << std::endl;
        }
    } else if (!line.empty()) {
        std::cout << "Unknown command. Type 'help' for commands." << std::endl;
    }
}

#ifndef _WIN32
// Poll in the server loop so partial input cannot block shutdown or race a save.
struct ConsoleInput {
    bool open = true;
    bool discard = false;
    std::string line;

    void Poll(kmp::GameServer& server) {
        if (!open) return;
        pollfd input{STDIN_FILENO, POLLIN, 0};
        if (poll(&input, 1, 0) <= 0) return;
        if (!(input.revents & (POLLIN | POLLHUP))) {
            open = false;
            return;
        }

        char buffer[1024];
        const ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
        if (count < 0 && (errno == EINTR || errno == EAGAIN)) return;
        if (count <= 0) {
            open = false;
            if (count == 0 && !discard && !line.empty() && g_running) HandleCommand(server, line);
            return;
        }
        for (ssize_t i = 0; i < count && g_running; ++i) {
            if (buffer[i] == '\n') {
                if (!discard) HandleCommand(server, line);
                discard = false;
                line.clear();
            } else if (buffer[i] != '\r' && !discard) {
                if (line.size() < 4096) line.push_back(buffer[i]);
                else discard = true;
            }
        }
    }
};
#endif

int main(int argc, char* argv[]) {
#ifdef _WIN32
    // Enable UTF-8 for console I/O so non-Latin characters (Chinese, Japanese, Korean)
    // display correctly in server logs and console output.
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    // Setup logging
    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    auto file_sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>("KenshiOnline_Server.log", true);
    auto logger = std::make_shared<spdlog::logger>("server",
        spdlog::sinks_init_list{console_sink, file_sink});
    spdlog::set_default_logger(logger);
    spdlog::set_level(spdlog::level::info);

    spdlog::info("+======================================+");
    spdlog::info("|    Kenshi-Online Dedicated Server     |");
    spdlog::info("|         v0.1.0 - Up to 16 Players    |");
    spdlog::info("+======================================+");

    // Load server config
    kmp::ServerConfig config;
    std::string configPath = "server.json";
    if (argc > 1) configPath = argv[1];

    if (config.Load(configPath)) {
        spdlog::info("Loaded config from: {}", configPath);
    } else {
#ifdef _WIN32
        spdlog::info("No config found at '{}', using defaults", configPath);
        config.Save(configPath);
        spdlog::info("Default config saved to: {}", configPath);
#else
        spdlog::error("Cannot load server configuration '{}', refusing to start", configPath);
        return 1;
#endif
    }

    // Signal handlers
    std::signal(SIGINT, SignalHandler);
    std::signal(SIGTERM, SignalHandler);

    // Create and start server
    kmp::GameServer server;
    if (!server.Start(config)) {
        spdlog::error("Failed to start server!");
        return 1;
    }

    // Try to load saved world state
    server.LoadWorld();

    spdlog::info("Server '{}' started on port {} (max {} players)",
                 config.serverName, config.port, config.maxPlayers);
    spdlog::info("PvP: {} | Game Speed: {}x | Tick Rate: {} Hz",
                 config.pvpEnabled ? "Enabled" : "Disabled",
                 config.gameSpeed, config.tickRate);
    spdlog::info("Auto-save: every 60 seconds");
    spdlog::info("Type 'help' for commands, 'stop' to shutdown");

#ifdef _WIN32
    std::thread consoleThread([&server]() {
        std::string line;
        while (g_running && std::getline(std::cin, line)) {
            if (g_running) HandleCommand(server, line);
        }
    });
#else
    ConsoleInput console;
#endif

    // Main server loop
    auto lastTick = std::chrono::steady_clock::now();
    int tickIntervalMs = (config.tickRate > 0) ? (1000 / config.tickRate) : 50;

    while (g_running) {
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastTick);

        if (elapsed.count() >= tickIntervalMs) {
            float deltaTime = elapsed.count() / 1000.f;
            lastTick = now;

#ifndef _WIN32
            console.Poll(server);
            if (!g_running) break;
#endif
            server.Update(deltaTime);
        }

        // Sleep a bit to avoid busy-waiting
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    spdlog::info("Shutting down...");
    server.SaveWorld();
    server.Stop();

#ifdef _WIN32
    // Console thread blocks on stdin. Detach it so we don't hang.
    // The thread checks g_running, so it will exit on next input or EOF.
    // We've already called Stop() so there's nothing left to access.
    if (consoleThread.joinable()) {
        consoleThread.detach();
    }
#endif

    spdlog::info("Server stopped.");
    spdlog::shutdown();
    return 0;
}
