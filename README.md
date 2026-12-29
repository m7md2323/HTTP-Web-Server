# Multithreaded HTTP Web Server & Caching Proxy (Introduction to networks project class).

### Note: This can run only on linux distro, or you can use WSL.

A dual-purpose C++17 network application built on raw POSIX TCP sockets (`socket`, `bind`, `listen`, `accept`, `select`, `std::thread`):


## Overview:

- **Local HTTP Web Server:** Serves static assets from `./www/` with dynamic MIME types and path-traversal protection, currently it only support the GET method.
- **Caching Forward HTTP Proxy:** Forwards `http://` requests and caches `200 OK` responses under `./cache/`, with deterministic filename hashing for each request.
- **HTTPS CONNECT Tunnel:** Relays encrypted TLS traffic bidirectionally via `select()`.

## Screenshots

### Server Startup
![Server Startup](docs/screenshots/Start_Server.PNG)

### Local Web Page
![Local Web Page](docs/screenshots/Web_Local_Page.PNG)

### MIME Types & Headers
![MIME Types and Headers](docs/screenshots/MIME_Type.PNG)

### HTTP Proxy Cache Miss & Hit
![HTTP Proxy Cache Miss and Hit](docs/screenshots/Cache_HitAndMiss.PNG)

### HTTPS CONNECT Tunnel
![HTTPS CONNECT Tunnel](docs/screenshots/HTTPS%20Tunnel.PNG)

## Build & Run

```bash
make
./server_proxy 8080
```
