// RAII wrapper that owns a TCP socket fd, closes it automatically on scope exit,
// and provides a safe send_all() helper for partial TCP writes.
#pragma once

#include <cerrno>
#include <cstddef>
#include <string_view>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <utility>

class SocketGuard
{
public:

    explicit SocketGuard(int fd = -1) noexcept{
        fd_ = fd;
    }

    // Destructor calls reset() so the socket closes automatically whenever this object leaves scope
    ~SocketGuard() {
        reset();
    }

    // Delete copy constructor and copy assignment operator
    SocketGuard(const SocketGuard &) = delete;
    SocketGuard &operator=(const SocketGuard &) = delete;

    // Move constructor
    SocketGuard(SocketGuard &&other) noexcept{
        fd_ = std::exchange(other.fd_, -1);
    }

    // Move assignment
    SocketGuard &operator=(SocketGuard &&other) noexcept{
        if(&other == this){
            return *this;
        }
        reset();
        fd_ = other.fd_;
        other.fd_ = -1;
        return *this;
    }

    int get() const noexcept{
        return fd_;
    }

    // Return true if fd_ >= 0 (lets you write `if (!server_sock)`)
    explicit operator bool() const noexcept{
        return fd_ >= 0;
    }

    void reset(int new_fd = -1) noexcept{
        if(fd_ >= 0){
            ::close(fd_);
        }
        fd_ = new_fd;
    }

    // Set send/receive timeouts on the socket (0 disables timeout)
    void set_timeout(int seconds) const noexcept
    {
        if (fd_ < 0)
        {
            return;
        }
        timeval tv{};
        tv.tv_sec = seconds;
        tv.tv_usec = 0;
        setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(fd_, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    }

    // Safe Full-Buffer Sending
    bool send_all(const char *data, std::size_t length) const
    {
        std::size_t total_sent = 0;
        while (total_sent < length)
        {
            ssize_t send_res = ::send(fd_, data + total_sent, length - total_sent, 0);
            if (send_res < 0)
            {
                if (errno == EINTR)
                {
                    continue;
                }
                return false;
            }
            if (send_res == 0)
            {
                return false;
            }
            total_sent += static_cast<std::size_t>(send_res);
        }
        return true;
    }

    // Overload that calls send_all(sv.data(), sv.size())
    bool send_all(std::string_view sv) const
    {
        return send_all(sv.data(), sv.size());
    }

private:
    // Store the raw POSIX file descriptor
    int fd_;
};