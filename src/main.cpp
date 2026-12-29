#include <iostream>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <mutex>
#include <thread>
#include <cstdlib>
#include <csignal>
#include <sys/time.h>
#include "socket_guard.hpp"
#include "http_parser.hpp"
#include "logger.hpp"
#include "static_server.hpp"
#include "http_proxy.hpp"
#include "https_tunnel.hpp"

using namespace std;

// Worker Thread Entry Point
void handle_client(SocketGuard client_sock, std::string client_ip, uint16_t client_port)
{
    // Prevent slow/idle clients from blocking a worker thread indefinitely
    client_sock.set_timeout(15);

    ParseResult res = read_and_parse_request(client_sock.get());
    if (res.status == ParseStatus::CLOSED)
    {
        return;
    }

    if (res.status == ParseStatus::BAD_REQUEST)
    {
        log_event("400 Bad Request", client_ip + ":" + to_string(client_port));
        client_sock.send_all(build_error_response(400, "Bad Request", "Malformed HTTP request."));
        return;
    }

    if (res.status == ParseStatus::METHOD_NOT_ALLOWED)
    {
        log_event("405 Method Not Allowed", res.request.method + " from " + client_ip + ":" + to_string(client_port));
        client_sock.send_all(build_error_response(405, "Method Not Allowed", "Only GET, HEAD, and CONNECT methods are supported."));
        return;
    }

    // Dispatch valid requests to the local server, HTTP caching proxy, or HTTPS tunnel
    switch (res.request.route)
    {
    case RouteType::LOCAL_ORIGIN:
        handle_local_request(client_sock, res.request);
        break;
    case RouteType::HTTPS_TUNNEL:
        handle_https_tunnel(client_sock, res.request);
        break;
    case RouteType::HTTP_PROXY:
        handle_http_proxy(client_sock, res.request);
        break;
    default:
        log_event("405 Method Not Allowed", "Service not supported");
        client_sock.send_all(build_error_response(405, "Method Not Allowed", "Service not supported."));
        break;
    }
}

// Main Server Entry Point
int main(int argc, char *argv[])
{
    // Ignore SIGPIPE so abrupt client disconnects don't crash the whole server
    std::signal(SIGPIPE, SIG_IGN);

    // Default port is 8080; accept an optional CLI port in range 1..65535
    int port = 8080;
    if (argc >= 2)
    {
        try
        {
            int parsed = std::stoi(argv[1]);
            if (parsed >= 1 && parsed <= 65535)
            {
                port = parsed;
            }
            else
            {
                std::cerr << "Invalid port range (expected 1-65535), using default 8080.\n";
            }
        }
        catch (const std::exception &)
        {
            std::cerr << "Invalid port argument, using default 8080.\n";
        }
    }

    // Create an IPv4 TCP socket
    int server_socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket_fd < 0)
    {
        perror("server: socket");
        exit(1);
    }
    SocketGuard server_socket(server_socket_fd);

    // Enable SO_REUSEADDR so you can restart immediately without "Address already in use"
    int opt_value = 1;
    int set_opt_res = setsockopt(server_socket.get(), SOL_SOCKET, SO_REUSEADDR, &opt_value, sizeof(opt_value));
    if (set_opt_res < 0)
    {
        perror("setsockopt");
        exit(1);
    }

    // Bind to localhost (127.0.0.1) on the configured port
    struct sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    server_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    // Bind the socket to that IP and port
    int bind_res = bind(server_socket.get(), (struct sockaddr *)&server_addr, sizeof(server_addr));
    if (bind_res < 0)
    {
        perror("server: bind");
        exit(1);
    }

    // Start listening
    int listen_res = listen(server_socket.get(), SOMAXCONN);
    if (listen_res < 0)
    {
        perror("listen");
        exit(1);
    }

    // Log Server start event
    log_event("SERVER START", "Listening on 127.0.0.1:" + std::to_string(port));

    // Main loop server entry point
    while (true)
    {

        // Client data
        sockaddr_in client_addr{};
        socklen_t client_len = sizeof(client_addr);

        // Accept new client connection
        int client_fd = accept(server_socket.get(), (struct sockaddr *)&client_addr, &client_len);
        if (client_fd < 0)
        {
            perror("accept");
            continue;
        }

        // Convert the IP address to string (or char array).
        char to_string_buffer[INET_ADDRSTRLEN];
        inet_ntop(client_addr.sin_family, &client_addr.sin_addr, to_string_buffer, sizeof(to_string_buffer));

        // Make a thread to handle this client request, and detach it.
        std::thread running(handle_client, SocketGuard(client_fd), to_string_buffer, ntohs(client_addr.sin_port));
        running.detach();
    }
}