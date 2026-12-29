# Multithreaded HTTP Web Server and Caching Proxy

> **Note:** Built with POSIX sockets (`sys/socket.h`, `select`), so it runs on **Linux** or **WSL** (Windows Subsystem for Linux).

A combined C++17 network application built from scratch on raw TCP sockets (`socket`, `bind`, `listen`, `accept`, `select`, `std::thread`) for the Fundamentals of Computer Networks course.

## Table of Contents

* [Overview](#overview)
* [Project Structure](#project-structure)
* [Build and Run](#build-and-run)
* [Testing](#testing)
* [Screenshots](#screenshots)
  * [Server Startup](#server-startup)
  * [Local Web Page](#local-web-page)
  * [MIME Types](#mime-types)
  * [Cache Miss and Hit](#cache-miss-and-hit)
  * [HTTPS CONNECT Tunnel](#https-connect-tunnel)

## Overview

* **Local HTTP Web Server:** Serves static assets from `./www/` with dynamic MIME types (`text/html`, `text/css`, `image/png`, `image/jpeg`, etc.), `GET`/`HEAD` support, and directory traversal protection.
* **Caching Forward HTTP Proxy:** Forwards `http://` requests to origin servers and caches `200 OK` responses under `./cache/` using deterministic URL hashing and mutex locking.
* **HTTPS CONNECT Tunnel:** Creates a bidirectional tunnel for encrypted TLS traffic between client and origin server using POSIX select().
* **Error Handling and Logging:** Returns `400`, `404`, `405`, and `502` responses with synchronized live console logs.

## Project Structure

```text
.
├── Makefile
├── src/
│   ├── main.cpp           # TCP listener, accept loop, worker thread dispatch
│   ├── http_parser.*      # HTTP/1.x request parser and route classifier
│   ├── static_server.*    # Local file serving, MIME lookup, directory guard
│   ├── http_proxy.*       # Forward HTTP proxy and disk cache
│   ├── https_tunnel.*     # HTTPS CONNECT tunnel using select()
│   ├── socket_guard.hpp   # RAII socket wrapper, timeouts, and send_all()
│   └── logger.*           # Synchronized console event logger
├── www/                   # Local web root (index.html, style.css, logo.png)
├── cache/                 # Disk cache for proxied HTTP responses
└── docs/screenshots/      # Demo screenshots
```

## Build and Run

```bash
make
./server_proxy 8080
```

To remove compiled build artifacts:

```bash
make clean
```

## Testing

```bash
# Local static assets and MIME headers
curl -I http://127.0.0.1:8080/index.html
curl -I http://127.0.0.1:8080/style.css
curl -I http://127.0.0.1:8080/logo.png

# Missing file and directory traversal check (404 Not Found)
curl -I http://127.0.0.1:8080/nonexistent.html
curl --path-as-is -I http://127.0.0.1:8080/../Makefile

# Plain HTTP proxy (1st run = CACHE MISS, 2nd run = CACHE HIT)
curl -i -x http://127.0.0.1:8080 http://neverssl.com/

# HTTPS CONNECT tunnel
curl -I -x http://127.0.0.1:8080 https://example.com/
```

## Screenshots

### Server Startup
![Server Startup](docs/screenshots/Start_Server.PNG)

### Local Web Page
![Local Web Page](docs/screenshots/Web_Local_Page.PNG)

### MIME Types
![MIME Types](docs/screenshots/MIME_Type.PNG)

### Cache Miss and Hit
![Cache Miss and Hit](docs/screenshots/Cache_HitAndMiss.PNG)

### HTTPS CONNECT Tunnel
![HTTPS CONNECT Tunnel](docs/screenshots/HTTPS%20Tunnel.PNG)
