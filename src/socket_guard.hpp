// ============================================================
// HELPER: RAII Socket Wrapper (src/socket_guard.hpp)
// ============================================================

// socket_guard main goal to protect 
// the process of creating socketes, copying them or moving the ownership.
// Also it manages the case where send system call does not send all the data,
//  so we have send_all method that makes sure everything is sent or report an error if exists.
#pragma once

// Includes you will need:
#include <cstddef>
#include <string_view>   
#include <sys/socket.h> 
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

    // Safe Full-Buffer Sending
    bool send_all(const char *data, std::size_t length) const{
        int total_sent = 0;
        while(total_sent!=length){
            int send_res = send(fd_, data + total_sent, length - total_sent,0);
            if (send_res <= 0){
                return false;
            }
            total_sent += send_res;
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