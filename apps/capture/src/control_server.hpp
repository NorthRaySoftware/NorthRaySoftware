// NorthRay Capture: the control pipe (0.34), the Windows side of core/control. One named pipe that only this Windows
// user can open, and only from this PC (PIPE_REJECT_REMOTE_CLIENTS); up to control::kMaxClients at once, each on a
// thread of its own with overlapped reads and writes. Lines that arrive are queued and the window is told with
// `message`; the window answers on its own thread with send() and broadcast().
#pragma once

#include <windows.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ncap {

class ControlServer {
public:
    ~ControlServer() { stop(); }
    bool start(HWND notify, UINT message, std::string& error);
    void stop();
    bool running() const { return listener_.joinable(); }

    struct Incoming { int client; std::string line; };
    std::vector<Incoming> take();
    void send(int client, const std::string& line);
    void broadcast(const std::string& line);
    int clients() const { return clientCount_.load(); }

private:
    struct Client;
    void listen();
    void serve(std::shared_ptr<Client> c);
    HANDLE makePipe(bool first, std::string& error);

    HWND notify_ = nullptr;
    UINT message_ = 0;
    HANDLE stop_ = nullptr;
    std::thread listener_;
    std::mutex m_;
    std::vector<Incoming> incoming_;
    std::vector<std::shared_ptr<Client>> clients_;
    std::atomic<int> clientCount_{0}, nextId_{1};
    PSECURITY_DESCRIPTOR sd_ = nullptr;
};

}  // namespace ncap
