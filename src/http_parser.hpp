#pragma once
#include <string>
#include <unordered_map>

// Destination handler chosen after inspecting the request method and URI
enum class RouteType
{
    LOCAL_ORIGIN,
    HTTP_PROXY,
    HTTPS_TUNNEL,
    INVALID
};

// Outcome of reading and validating an incoming HTTP request
enum class ParseStatus
{
    OK,
    CLOSED,
    BAD_REQUEST,
    METHOD_NOT_ALLOWED
};

// Parsed HTTP/1.x request metadata and lowercased headers
struct HttpRequest
{
    std::string method;
    std::string uri;
    std::string version;
    std::unordered_map<std::string, std::string> headers;
    RouteType route = RouteType::INVALID;
};

struct ParseResult
{
    ParseStatus status;
    HttpRequest request;
};

// Reads raw HTTP headers from a client socket and classifies the route
ParseResult read_and_parse_request(int client_fd);

// Builds a complete HTTP/1.1 HTML error response (e.g., 400, 404, 405, 502)
std::string build_error_response(int status_code, const std::string &status_text, const std::string &message);

