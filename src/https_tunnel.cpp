#include "https_tunnel.hpp"
#include "http_proxy.hpp"
#include "logger.hpp"

#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <string>

// Extracts host and port (defaulting to 443) from a CONNECT target like "example.com:443"
bool parse_connect_target(const std::string &uri, std::string &host, std::string &port)
{
    std::size_t colon_pos = uri.rfind(':');
    if (colon_pos == std::string::npos)
    {
        host = uri;
        port = "443";
    }
    else
    {
        host = uri.substr(0, colon_pos);
        port = uri.substr(colon_pos + 1);
        if (port.empty())
        {
            return false;
        }
    }

    return !host.empty();
}

// Forwards raw encrypted TLS bytes in both directions using select() until both sides close or time out
void relay_tunnel(const SocketGuard &client_sock, const SocketGuard &upstream_sock)
{
    int client_fd = client_sock.get();
    int upstream_fd = upstream_sock.get();
    if (client_fd >= FD_SETSIZE || upstream_fd >= FD_SETSIZE)
    {
        return;
    }

    bool client_open = true;
    bool upstream_open = true;
    char buffer[8192];

    while (client_open || upstream_open)
    {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        int max_fd = -1;

        if (client_open)
        {
            FD_SET(client_fd, &read_fds);
            max_fd = std::max(max_fd, client_fd);
        }
        if (upstream_open)
        {
            FD_SET(upstream_fd, &read_fds);
            max_fd = std::max(max_fd, upstream_fd);
        }

        struct timeval timeout{};
        timeout.tv_sec = 60;
        timeout.tv_usec = 0;

        int ready = ::select(max_fd + 1, &read_fds, nullptr, nullptr, &timeout);
        if (ready < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            break;
        }
        if (ready == 0)
        {
            break; // Idle timeout
        }

        // Relay data from client -> upstream (propagate half-close on EOF)
        if (client_open && FD_ISSET(client_fd, &read_fds))
        {
            ssize_t n = ::recv(client_fd, buffer, sizeof(buffer), 0);
            if (n > 0)
            {
                if (!upstream_sock.send_all(buffer, static_cast<std::size_t>(n)))
                {
                    break;
                }
            }
            else if (n == 0)
            {
                client_open = false;
                ::shutdown(upstream_fd, SHUT_WR);
            }
            else if (errno != EINTR)
            {
                break;
            }
        }

        // Relay data from upstream -> client (propagate half-close on EOF)
        if (upstream_open && FD_ISSET(upstream_fd, &read_fds))
        {
            ssize_t n = ::recv(upstream_fd, buffer, sizeof(buffer), 0);
            if (n > 0)
            {
                if (!client_sock.send_all(buffer, static_cast<std::size_t>(n)))
                {
                    break;
                }
            }
            else if (n == 0)
            {
                upstream_open = false;
                ::shutdown(client_fd, SHUT_WR);
            }
            else if (errno != EINTR)
            {
                break;
            }
        }
    }
}

// Connects to the target HTTPS server, replies "200 Connection Established", and starts the raw byte relay
void handle_https_tunnel(const SocketGuard &client_sock, const HttpRequest &req)
{
    std::string host;
    std::string port;

    if (!parse_connect_target(req.uri, host, port))
    {
        log_event("400 Bad Request", "Invalid CONNECT target: " + req.uri);
        client_sock.send_all(build_error_response(400, "Bad Request", "Invalid CONNECT target."));
        return;
    }

    int upstream_fd = connect_to_upstream(host, port);
    if (upstream_fd < 0)
    {
        log_event("502 Bad Gateway", "Failed to connect to " + host + ":" + port);
        client_sock.send_all(build_error_response(502, "Bad Gateway", "Could not connect to upstream server."));
        return;
    }

    SocketGuard upstream_sock(upstream_fd);
    client_sock.set_timeout(60);
    upstream_sock.set_timeout(60);

    const std::string established = "HTTP/1.1 200 Connection Established\r\n\r\n";
    if (!client_sock.send_all(established))
    {
        return;
    }

    log_event("HTTPS TUNNEL", host + ":" + port);
    relay_tunnel(client_sock, upstream_sock);
}