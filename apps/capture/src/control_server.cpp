#include "control_server.hpp"

#include "log.hpp"
#include "ncap/control.hpp"

#include <sddl.h>

#include <deque>

namespace ncap {

struct ControlServer::Client {
    int id = 0;
    HANDLE pipe = INVALID_HANDLE_VALUE;
    HANDLE wake = nullptr;   // set when there's something to send
    std::mutex m;
    std::deque<std::string> out;
    std::thread thread;
    std::atomic<bool> done{false};
};

namespace {

// "D:P(A;;GA;;;<this user>)": only the person running Capture (no Everyone, no other users, no network logons).
PSECURITY_DESCRIPTOR userOnlyDescriptor() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return nullptr;
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    std::vector<BYTE> buf(size);
    PSECURITY_DESCRIPTOR sd = nullptr;
    LPWSTR sid = nullptr;
    if (size && GetTokenInformation(token, TokenUser, buf.data(), size, &size) &&
        ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buf.data())->User.Sid, &sid)) {
        const std::wstring sddl = L"D:P(A;;GA;;;" + std::wstring(sid) + L")";
        ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &sd, nullptr);
        LocalFree(sid);
    }
    CloseHandle(token);
    return sd;
}

}  // namespace

HANDLE ControlServer::makePipe(bool first, std::string& error) {
    SECURITY_ATTRIBUTES sa{sizeof sa, sd_, FALSE};
    const DWORD open = PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | (first ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0);
    HANDLE h = CreateNamedPipeW(control::kPipeName, open, PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                                control::kMaxClients, 64 * 1024, 64 * 1024, 0, sd_ ? &sa : nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD e = GetLastError();
        error = e == ERROR_ACCESS_DENIED ? "another program already has Capture's control pipe" : "couldn't make the pipe (" + std::to_string(e) + ")";
    }
    return h;
}

bool ControlServer::start(HWND notify, UINT message, std::string& error) {
    if (running()) return true;
    notify_ = notify;
    message_ = message;
    if (!sd_) sd_ = userOnlyDescriptor();
    if (!sd_) {
        error = "couldn't limit the pipe to this Windows user";
        return false;
    }
    // Made here first, so a name another program took is reported now rather than failing quietly on the thread.
    HANDLE first = makePipe(true, error);
    if (first == INVALID_HANDLE_VALUE) return false;
    stop_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    listener_ = std::thread([this, first] {
        HANDLE pipe = first;
        HANDLE connected = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        while (pipe != INVALID_HANDLE_VALUE) {
            OVERLAPPED ov{};
            ov.hEvent = connected;
            ResetEvent(connected);
            bool ok = ConnectNamedPipe(pipe, &ov) != 0;
            if (!ok) {
                const DWORD e = GetLastError();
                if (e == ERROR_PIPE_CONNECTED) {
                    ok = true;
                } else if (e == ERROR_IO_PENDING) {
                    HANDLE waits[2] = {connected, stop_};
                    if (WaitForMultipleObjects(2, waits, FALSE, INFINITE) != WAIT_OBJECT_0) {
                        CancelIo(pipe);
                        CloseHandle(pipe);
                        break;
                    }
                    DWORD n = 0;
                    ok = GetOverlappedResult(pipe, &ov, &n, FALSE) != 0;
                }
            }
            if (ok) {
                auto c = std::make_shared<Client>();
                c->id = nextId_++;
                c->pipe = pipe;
                c->wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
                {
                    std::lock_guard<std::mutex> l(m_);
                    // Clients that have gone are let go here.
                    for (auto it = clients_.begin(); it != clients_.end();)
                        if ((*it)->done) {
                            if ((*it)->thread.joinable()) (*it)->thread.join();
                            it = clients_.erase(it);
                        } else {
                            ++it;
                        }
                    clients_.push_back(c);
                    clientCount_ = (int)clients_.size();
                }
                c->thread = std::thread([this, c] { serve(c); });
            } else {
                CloseHandle(pipe);
            }
            std::string err;
            pipe = makePipe(false, err);
            if (pipe == INVALID_HANDLE_VALUE) {
                // All instances busy: wait a little for one to free up.
                if (WaitForSingleObject(stop_, 500) == WAIT_OBJECT_0) break;
                pipe = makePipe(false, err);
                if (pipe == INVALID_HANDLE_VALUE && WaitForSingleObject(stop_, 0) != WAIT_OBJECT_0) {
                    log::warn("Control pipe: " + err);
                    while (pipe == INVALID_HANDLE_VALUE && WaitForSingleObject(stop_, 1000) != WAIT_OBJECT_0) pipe = makePipe(false, err);
                }
            }
        }
        CloseHandle(connected);
    });
    return true;
}

void ControlServer::serve(std::shared_ptr<Client> c) {
    HANDLE readDone = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE writeDone = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    control::LineReader lines;
    char buf[4096];
    OVERLAPPED rov{};
    bool reading = false, alive = true;
    while (alive) {
        if (!reading) {
            rov = {};
            rov.hEvent = readDone;
            ResetEvent(readDone);
            DWORD n = 0;
            if (ReadFile(c->pipe, buf, sizeof buf, &n, &rov)) {
                SetEvent(readDone);   // finished at once; picked up below like any other
            } else if (GetLastError() != ERROR_IO_PENDING) {
                break;
            }
            reading = true;
        }
        HANDLE waits[3] = {readDone, c->wake, stop_};
        const DWORD w = WaitForMultipleObjects(3, waits, FALSE, INFINITE);
        if (w == WAIT_OBJECT_0 + 2) break;
        if (w == WAIT_OBJECT_0) {
            DWORD n = 0;
            reading = false;
            if (!GetOverlappedResult(c->pipe, &rov, &n, FALSE) || n == 0) break;
            lines.feed(buf, n);
            std::string line;
            bool any = false;
            while (lines.next(line)) {
                std::lock_guard<std::mutex> l(m_);
                if (incoming_.size() < 256) incoming_.push_back({c->id, line}), any = true;
            }
            if (lines.overflow()) {
                log::warn("Control pipe: a line too long; letting that app go");
                break;
            }
            if (any && notify_) PostMessageW(notify_, message_, 0, 0);
        }
        // Anything to send (checked after every wake, since a read and a send can come together).
        for (;;) {
            std::string out;
            {
                std::lock_guard<std::mutex> l(c->m);
                if (c->out.empty()) break;
                out = std::move(c->out.front());
                c->out.pop_front();
            }
            out += '\n';
            OVERLAPPED wov{};
            wov.hEvent = writeDone;
            ResetEvent(writeDone);
            DWORD n = 0;
            if (!WriteFile(c->pipe, out.data(), (DWORD)out.size(), &n, &wov)) {
                if (GetLastError() != ERROR_IO_PENDING) { alive = false; break; }
                HANDLE ws[2] = {writeDone, stop_};
                // A client that stops reading for 5 s is let go rather than holding Capture up.
                const DWORD r = WaitForMultipleObjects(2, ws, FALSE, 5000);
                if (r != WAIT_OBJECT_0 || !GetOverlappedResult(c->pipe, &wov, &n, FALSE)) { alive = false; break; }
            }
        }
    }
    CancelIo(c->pipe);
    if (reading) {
        DWORD n = 0;
        GetOverlappedResult(c->pipe, &rov, &n, TRUE);
    }
    DisconnectNamedPipe(c->pipe);
    CloseHandle(c->pipe);
    CloseHandle(c->wake);
    CloseHandle(readDone);
    CloseHandle(writeDone);
    c->done = true;
    --clientCount_;
}

void ControlServer::stop() {
    if (!running()) return;
    SetEvent(stop_);
    listener_.join();
    std::vector<std::shared_ptr<Client>> all;
    {
        std::lock_guard<std::mutex> l(m_);
        all.swap(clients_);
        incoming_.clear();
    }
    for (auto& c : all)
        if (c->thread.joinable()) c->thread.join();
    clientCount_ = 0;
    CloseHandle(stop_);
    stop_ = nullptr;
    if (sd_) {
        LocalFree(sd_);
        sd_ = nullptr;
    }
}

std::vector<ControlServer::Incoming> ControlServer::take() {
    std::lock_guard<std::mutex> l(m_);
    std::vector<Incoming> out;
    out.swap(incoming_);
    return out;
}

void ControlServer::send(int client, const std::string& line) {
    std::lock_guard<std::mutex> l(m_);
    for (auto& c : clients_)
        if (c->id == client && !c->done) {
            {
                std::lock_guard<std::mutex> cl(c->m);
                if (c->out.size() < 512) c->out.push_back(line);
            }
            SetEvent(c->wake);
        }
}

void ControlServer::broadcast(const std::string& line) {
    std::lock_guard<std::mutex> l(m_);
    for (auto& c : clients_)
        if (!c->done) {
            {
                std::lock_guard<std::mutex> cl(c->m);
                if (c->out.size() < 512) c->out.push_back(line);
            }
            SetEvent(c->wake);
        }
}

}  // namespace ncap
