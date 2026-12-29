#include "http_proxy.hpp"
#include "logger.hpp"

#include <netdb.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <cerrno>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

// Single shared mutex protecting reads/writes to ./cache/
static std::mutex cache_mtx;

struct ParsedUrl
{
    std::string host;
    std::string port = "80";
    std::string path = "/";
};

// To strip out parameters host, port and path
bool parse_proxy_url(const std::string &uri, ParsedUrl &out)
{
    if (uri.find("http://") != 0)
    {
        return false;
    }

    std::string raw = uri.substr(7);

    std::size_t first_slash = raw.find('/');

    std::string host_with_port = raw.substr(0, first_slash);

    std::size_t find_double_dot = host_with_port.find(':');
    if (find_double_dot == std::string::npos)
    {
        // there is no port provided, so we stick with the default 80
        out.host = host_with_port;
        out.port = "80";
    }
    else
    {
        out.host = host_with_port.substr(0, find_double_dot);
        out.port = host_with_port.substr(find_double_dot + 1);

        if (out.port.empty())
            return false;
    }
    out.path = (first_slash == std::string::npos) ? "/" : raw.substr(first_slash);

    if (out.host.empty())
        return false;

    return true;
}

// Opens a TCP connection to the target host and port; returns socket fd or -1 on failure
int connect_to_upstream(const std::string &host, const std::string &port)
{
    struct addrinfo hints{}, *res = nullptr;

    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    int status = getaddrinfo(host.c_str(), port.c_str(), &hints, &res);
    if (status != 0)
    {
        return -1;
    }

    struct addrinfo *p;
    for (p = res; p != NULL; p = p->ai_next)
    {
        int sock = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (sock >= 0)
        {
            int conn = connect(sock, p->ai_addr, p->ai_addrlen);
            if (conn == 0)
            {
                freeaddrinfo(res);
                return sock;
            }
            else
            {
                close(sock);
            }
        }
    }

    freeaddrinfo(res);
    return -1;
}

// Maps a URL to a deterministic filename inside ./cache/ using its hash
fs::path get_cache_path(const std::string &url)
{
    std::error_code ec;
    fs::create_directories("./cache", ec);

    std::size_t hash_val = std::hash<std::string>{}(url);
    return fs::path("./cache") / (std::to_string(hash_val) + ".cache");
}

// Thread-safely reads a cached raw HTTP response from disk if it exists
bool try_read_cache(const fs::path &cache_file, std::vector<char> &out_bytes)
{
    std::lock_guard<std::mutex> lock(cache_mtx);

    std::error_code ec;
    if (!fs::exists(cache_file, ec) || !fs::is_regular_file(cache_file, ec))
    {
        return false;
    }

    std::ifstream file(cache_file, std::ios::binary | std::ios::ate);
    if (!file)
    {
        return false;
    }

    std::streamsize size = file.tellg();
    if (size <= 0)
    {
        return false;
    }

    out_bytes.resize(static_cast<std::size_t>(size));
    file.seekg(0, std::ios::beg);

    return static_cast<bool>(file.read(out_bytes.data(), size));
}

// Thread-safely writes a complete HTTP response to ./cache/
void write_cache(const fs::path &cache_file, const std::vector<char> &data)
{
    if (data.empty())
    {
        return;
    }

    std::lock_guard<std::mutex> lock(cache_mtx);

    std::ofstream file(cache_file, std::ios::binary | std::ios::trunc);
    if (!file)
    {
        return;
    }

    file.write(data.data(), static_cast<std::streamsize>(data.size()));
    file.flush();
}

// Rebuilds an origin-form HTTP/1.1 request to send to the upstream server
std::string build_upstream_request(const ParsedUrl &url, const HttpRequest &req)
{
    std::string out = req.method + " " + url.path + " HTTP/1.1\r\n";

    out += "Host: " + url.host;
    if (url.port != "80")
    {
        out += ":" + url.port;
    }
    out += "\r\n";

    out += "Connection: close\r\n";

    // Forward client headers while stripping hop-by-hop / rewritten headers (keys are lowercase)
    for (const auto &[key, value] : req.headers)
    {
        if (key == "host" || key == "connection" || key == "proxy-connection")
        {
            continue;
        }
        out += key + ": " + value + "\r\n";
    }

    out += "\r\n";
    return out;
}

// Checks that the response starts with an HTTP/1.x 200 status line before caching
bool is_cacheable_ok_response(const std::vector<char> &response)
{
    if (response.size() < 12)
    {
        return false;
    }
    std::string_view prefix(response.data(), 12);
    return prefix.rfind("HTTP/1.", 0) == 0 && prefix.substr(8, 4) == " 200";
}

// Serves cached GET responses on HIT, or fetches from origin, streams to client, and caches 200 OK on MISS
void handle_http_proxy(const SocketGuard &client_sock, const HttpRequest &req)
{
    ParsedUrl parsed_uri;
    if (!parse_proxy_url(req.uri, parsed_uri))
    {
        log_event("400 Bad Request", "Could not parse proxy URI: " + req.uri);
        client_sock.send_all(build_error_response(400, "Bad Request", "Invalid proxy URI."));
        return;
    }

    bool use_cache = (req.method == "GET");
    fs::path cache_file = get_cache_path(req.uri);
    if (use_cache)
    {
        std::vector<char> cache_data;
        if (try_read_cache(cache_file, cache_data))
        {
            log_event("CACHE HIT", req.uri);
            client_sock.send_all(cache_data.data(), cache_data.size());
            return;
        }
        log_event("CACHE MISS", req.uri);
    }

    int upstream_fd = connect_to_upstream(parsed_uri.host, parsed_uri.port);
    if (upstream_fd < 0)
    {
        log_event("502 Bad Gateway", "Failed to connect to " + parsed_uri.host + ":" + parsed_uri.port);
        client_sock.send_all(build_error_response(502, "Bad Gateway", "Could not connect to upstream server."));
        return;
    }

    SocketGuard upstream_sock(upstream_fd);
    upstream_sock.set_timeout(15);

    std::string upstream_req = build_upstream_request(parsed_uri, req);
    if (!upstream_sock.send_all(upstream_req))
    {
        log_event("502 Bad Gateway", "Failed to send request to " + parsed_uri.host);
        client_sock.send_all(build_error_response(502, "Bad Gateway", "Failed to send request to upstream server."));
        return;
    }

    std::vector<char> full_response;
    char buffer[8192];
    bool complete = true;

    while (true)
    {
        ssize_t bytes_read = ::recv(upstream_sock.get(), buffer, sizeof(buffer), 0);
        if (bytes_read > 0)
        {
            if (!client_sock.send_all(buffer, static_cast<std::size_t>(bytes_read)))
            {
                complete = false;
                break;
            }
            full_response.insert(full_response.end(), buffer, buffer + bytes_read);
        }
        else if (bytes_read == 0)
        {
            break; // Upstream closed connection cleanly
        }
        else
        {
            if (errno == EINTR)
            {
                continue;
            }
            complete = false;
            break;
        }
    }

    if (!complete && full_response.empty())
    {
        log_event("502 Bad Gateway", "Upstream timeout or read error for " + parsed_uri.host);
        client_sock.send_all(build_error_response(502, "Bad Gateway", "Upstream server timed out or closed the connection."));
        return;
    }

    if (use_cache && complete && is_cacheable_ok_response(full_response))
    {
        write_cache(cache_file, full_response);
    }

    log_event("PROXY OK", req.uri + " (" + std::to_string(full_response.size()) + " bytes)");
}