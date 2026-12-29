#pragma once

#include "socket_guard.hpp"
#include "http_parser.hpp"
#include <string>

// Handles absolute-URI HTTP proxy requests (e.g., GET http://example.com/page)
// with thread-safe disk caching under ./cache/
void handle_http_proxy(const SocketGuard &client_sock, const HttpRequest &req);
int connect_to_upstream(const std::string &host, const std::string &port);