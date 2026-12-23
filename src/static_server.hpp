#pragma once

#include "http_parser.hpp"
#include "socket_guard.hpp"

// Serves local files from ./www/ for RouteType::LOCAL_ORIGIN requests
void handle_local_request(const SocketGuard &client_sock, const HttpRequest &req);