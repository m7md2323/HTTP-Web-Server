#pragma once

#include "socket_guard.hpp"
#include "http_parser.hpp"

// Handles HTTPS CONNECT tunneling requests (e.g., CONNECT example.com:443 HTTP/1.1)
// by establishing a bidirectional raw byte relay using select() I/O multiplexing.
void handle_https_tunnel(const SocketGuard &client_sock, const HttpRequest &req);