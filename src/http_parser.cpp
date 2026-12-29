// HTTP/1.1 request parser and route classifier (Local / HTTP Proxy / HTTPS Tunnel)
#include "http_parser.hpp"
#include <sys/socket.h>
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <sstream>
#include <string_view>

// Cap header size at 16 KB to protect against oversized or malformed requests
constexpr std::size_t MAX_HEADER_BYTES = 16384;

// Removes leading and trailing whitespace/newlines from a header token
std::string trim(const std::string &s)
{
    std::size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos)
    {
        return "";
    }
    std::size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

// Converts a string to lowercase for case-insensitive header lookup
std::string to_lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c)
                   { return static_cast<char>(std::tolower(c)); });
    return s;
}

// Reads from the client socket until "\r\n\r\n", parses the request line/headers, and assigns a route
ParseResult read_and_parse_request(int client_fd)
{
    HttpRequest req;
    std::string raw_buffer;
    char chunk[1024];

    std::size_t header_end = std::string::npos;

    // Accumulate incoming bytes until the end-of-headers marker arrives
    while (true)
    {
        if (raw_buffer.size() >= MAX_HEADER_BYTES)
        {
            return {ParseStatus::BAD_REQUEST, {}};
        }
        ssize_t bytes_read = ::recv(client_fd, chunk, sizeof(chunk), 0);

        if (bytes_read < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            return {raw_buffer.empty() ? ParseStatus::CLOSED : ParseStatus::BAD_REQUEST, {}};
        }
        if (bytes_read == 0)
        {
            return {raw_buffer.empty() ? ParseStatus::CLOSED : ParseStatus::BAD_REQUEST, {}};
        }

        raw_buffer.append(chunk, static_cast<std::size_t>(bytes_read));
        header_end = raw_buffer.find("\r\n\r\n");
        if (header_end != std::string::npos)
        {
            break;
        }
    }
    if (header_end == std::string::npos)
    {
        return {ParseStatus::BAD_REQUEST, {}};
    }

    // Parse the request line: "<METHOD> <URI> <HTTP/1.x>"
    std::string header_block = raw_buffer.substr(0, header_end);
    std::istringstream stream(header_block);

    std::string request_line;
    if (!std::getline(stream, request_line))
    {
        return {ParseStatus::BAD_REQUEST, {}};
    }

    if (!request_line.empty() && request_line.back() == '\r')
    {
        request_line.pop_back();
    }

    std::istringstream line_stream(request_line);
    std::string extra;

    if (!(line_stream >> req.method >> req.uri >> req.version) || (line_stream >> extra))
    {
        return {ParseStatus::BAD_REQUEST, {}};
    }

    if (req.version.rfind("HTTP/1.", 0) != 0)
    {
        return {ParseStatus::BAD_REQUEST, {}};
    }

    // Parse each "Key: Value" header line into the lowercased header map
    std::string line;
    while (std::getline(stream, line))
    {

        if (line.empty())
        {
            continue;
        }

        if (line.back() == '\r')
        {
            line.pop_back();
        }

        std::size_t colon_pos = line.find(':');
        if (colon_pos == std::string::npos || colon_pos == 0)
        {
            return {ParseStatus::BAD_REQUEST, {}};
        }
        std::string key = to_lower(trim(line.substr(0, colon_pos)));
        if (key.empty())
        {
            return {ParseStatus::BAD_REQUEST, {}};
        }

        std::string value = trim(line.substr(colon_pos + 1));

        req.headers[key] = value;
    }
    // Allow only GET, HEAD, and CONNECT; reject other methods with 405
    if (req.method != "GET" && req.method != "HEAD" && req.method != "CONNECT")
    {
        return {ParseStatus::METHOD_NOT_ALLOWED, req};
    }

    // Route based on method and URI format (relative path vs. full http:// URL vs. host:port)
    if (req.method == "CONNECT")
    {
        if (req.uri.empty() || req.uri[0] == '/')
        {
            return {ParseStatus::BAD_REQUEST, {}};
        }
        req.route = RouteType::HTTPS_TUNNEL;
    }
    else if ((req.method == "GET" || req.method == "HEAD") && !req.uri.empty() && req.uri[0] == '/')
    {
        req.route = RouteType::LOCAL_ORIGIN;
    }
    else if ((req.method == "GET" || req.method == "HEAD") && req.uri.rfind("http://", 0) == 0)
    {
        req.route = RouteType::HTTP_PROXY;
    }
    else
    {
        return {ParseStatus::BAD_REQUEST, {}};
    }

    return {ParseStatus::OK, req};
}

std::string build_error_response(int status_code, const std::string &status_text, const std::string &message)
{
    // Build a small HTML body first so we can measure its exact length
    std::string body =
        "<!DOCTYPE html><html><body><h1>" +
        std::to_string(status_code) + " " + status_text +
        "</h1><p>" + message + "</p></body></html>";

    // Build the HTTP/1.1 status line + headers + blank line + body
    std::ostringstream response;
    response << "HTTP/1.1 " << status_code << " " << status_text << "\r\n"
             << "Content-Type: text/html; charset=utf-8\r\n"
             << "Content-Length: " << body.size() << "\r\n"
             << "Connection: close\r\n"
             << "\r\n"
             << body;

    return response.str();
}