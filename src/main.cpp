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

using namespace std;

void set_socket_timeouts(int fd, int seconds)
{    
    timeval tv{};
    tv.tv_sec = seconds;
    tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
}

// Worker Thread Entry Point
void handle_client(SocketGuard client_sock, std::string client_ip, uint16_t client_port)
{
    // We will first get the socket file descriptor id(a simple integer)
    int client_sockfd = client_sock.get();
    // Make sure our server doesn't get stuck on any client request, killing the process after 15 seconds.
    set_socket_timeouts(client_sockfd,15);

    // Check the result status of parsing the request, and direct it to the right method
    ParseResult res = read_and_parse_request(client_sockfd);
    if(res.status == ParseStatus::BAD_REQUEST){
        log_event("400 Bad Request", client_ip + ":" + to_string(client_port));
        string error = build_error_response(400, "Bad Request", "");
        client_sock.send_all(error);
    }

    if (res.status == ParseStatus::METHOD_NOT_ALLOWED){
        log_event("405 Method Not Allowed", client_ip + ":" + to_string(client_port));
        string error = build_error_response(405, "Method Not Allowed", "");
        client_sock.send_all(error);
    }

    if (res.status == ParseStatus::OK){
        switch (res.request.route)
        {
        case RouteType::LOCAL_ORIGIN:
            handle_local_request(client_sock, res.request);
            break;
        case RouteType::HTTPS_TUNNEL:
            // handle_https_tunnel() ------ (2)
            break;
        case RouteType::HTTP_PROXY:
            // handle_http_proxy() --------(3)
            break;
        default:
            // handle_invalid_request ------(4)
            break;
        }
    }

}

//Main Server Entry Point
int main(int argc, char *argv[])
{
    // TODO: Ignore SIGPIPE using std::signal(SIGPIPE, SIG_IGN)
    //       so abrupt client disconnects don't crash the whole server
    std::signal(SIGPIPE, SIG_IGN);
    // TODO: Set default port = 8080
    int port = 8080;
    // TODO: If argc >= 2, parse argv[1] into a port number and validate it (1..65535)
    if(argc>=2){
        if(stoi(argv[1]) >=1 && stoi(argv[1]) <=65535){
            port = stoi(argv[1]);
        }
        
    }
    // TODO: Create an IPv4 TCP socket using socket(AF_INET, SOCK_STREAM, 0)
    //       Wrap it in SocketGuard and exit with error if invalid
    int server_socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if(server_socket_fd < 0){
        perror("server: socket");
        exit(1);
    }
    SocketGuard server_socket(server_socket_fd);
    // TODO: Enable SO_REUSEADDR using setsockopt()
    //       so you can restart immediately without "Address already in use"
    int opt_value = 1;
    int set_opt_res = setsockopt(server_socket.get(), SOL_SOCKET, SO_REUSEADDR,&opt_value,sizeof(opt_value));
    if(set_opt_res < 0){
        perror("setsockopt");
        exit(1);
    }
    // TODO: Create and zero-initialize a sockaddr_in struct
    //       - Set sin_family = AF_INET
    //       - Set sin_port = htons(port)
    //       - Convert "127.0.0.1" into sin_addr using inet_pton()
    struct sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    server_addr.sin_addr.s_addr = INADDR_ANY;
    // TODO: Bind the socket to that IP and port using bind()
    //       Check return value; print perror and exit on failure
    int bind_res = bind(server_socket.get(), (struct sockaddr *)&server_addr, sizeof(server_addr));
    if (bind_res < 0){
        perror("server: bind");
        exit(1);
    }
    // TODO: Start listening using listen(fd, SOMAXCONN)
    //       Check return value; print perror and exit on failure
    int listen_res = listen(server_socket.get(), SOMAXCONN);
    if (listen_res < 0)
    {
        perror("listen");
        exit(1);
    }
    // TODO: log_event("SERVER START", "Listening on 127.0.0.1:" + port)
    log_event("SERVER START", "Listening on 127.0.0.1:" + std::to_string(port));
    // TODO: Infinite accept loop:
    //       while (true) {
    //           - Declare sockaddr_in client_addr and socklen_t client_len
    //           - Call accept() to wait for the next client connection
    //           - If accept() returns < 0, print perror and continue (don't crash)
    //           - Convert client_addr.sin_addr to string using inet_ntop()
    //           - Convert client_addr.sin_port to host byte order using ntohs()
    //           - Spawn a std::thread running handle_client(...)
    //             Pass SocketGuard(client_fd), ip string, and port
    //           - Call .detach() on the thread so the loop immediately accepts the next client
    //       }
    while(true){
        sockaddr_in client_addr;
        socklen_t client_len;
        int client_fd = accept(server_socket.get(), (struct sockaddr *)&client_addr, &client_len);
        if (client_fd < 0)
        {
            perror("accept");
            continue;
        }
        // inet_ntop(their_addr.ss_family,get_in_addr((struct sockaddr *)&their_addr),s, sizeof s);

        char to_string_buffer[INET_ADDRSTRLEN];
        inet_ntop(client_addr.sin_family, &client_addr.sin_addr, to_string_buffer, sizeof(to_string_buffer));

        std::thread running(handle_client,SocketGuard(client_fd),to_string_buffer, ntohs(client_addr.sin_port));
        running.detach();
    }
    return 0;
}