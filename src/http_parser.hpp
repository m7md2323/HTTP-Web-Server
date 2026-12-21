#pragma once
#include <string>
#include <unordered_map>

enum class RouteType
{
    LOCAL_ORIGIN,
    HTTP_PROXY,
    HTTPS_TUNNEL,
    INVALID
};
enum class ParseStatus {
    OK,
    BAD_REQUEST,
    METHOD_NOT_ALLOWED
};

struct HttpRequest
{
    std::string method;
    std::string uri;
    std::string version;
    std::unordered_map<std::string, std::string> headers;
    RouteType route = RouteType::INVALID;
};

struct ParseResult{
    
    ParseStatus status;
    HttpRequest request;   
};

ParseResult read_and_parse_request(int client_fd);
std::string build_error_response(int status_code, const std::string &status_text, const std::string &message);

