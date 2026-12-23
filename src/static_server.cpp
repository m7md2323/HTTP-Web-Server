#include "static_server.hpp"
#include <iostream>
#include <algorithm>      
#include <cctype>
#include <filesystem>     
#include <fstream>        
#include <sstream>        
#include <string>
#include <vector>
#include <mutex>
#include "logger.hpp"

//Safe Path Resolution
namespace fs = std::filesystem;

std::filesystem::path resolve_path(const std::string &uri){

    std::error_code errcode;

    fs::path base_path = fs::weakly_canonical("./www", errcode);
    
    if(errcode){
        std::cout << "Faild to resolve ./www" << errcode.message();
        return {};
    }

    std::string raw = uri;

    if(raw.find('?')!=std::string::npos){
        raw = raw.substr(0, raw.find('?'));
    }

    if(raw == "/" || raw.empty()){
        raw = "/index.html";
    }
    if(!raw.empty() && raw.front() == '/'){
        raw.erase(0, 1);
    }


    fs::path candidate =fs::weakly_canonical(base_path / raw,errcode);
    if (errcode)
    {
        return {};
    }

    std::string base_str = base_path.string();
    std::string cand_str = candidate.string();
    bool starts_with_base = (cand_str.rfind(base_str, 0) == 0);
    bool valid_boundary = (cand_str.size() == base_str.size()) || (cand_str[base_str.size()] == '/');

    if (!starts_with_base || !valid_boundary)
    {
        return {};
    }

    return candidate;
}
// MIME Type Lookup
std::string get_mime_type(const fs::path &path){

    std::string ext = path.extension().string();
    for (std::size_t i = 0; i < ext.size();i++){
        ext[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(ext[i])));
    }

    if (ext == ".html" || ext == ".htm")
        return "text/html";

    if (ext == ".css" )
        return "text/css";

    if (ext == ".png")
        return "image/png";

    if (ext == ".js")
        return "application/javascript";

    if (ext == ".jpg" || ext == ".jpeg")
        return "image/jpeg";

    if (ext == ".gif")
        return "image/gif";

    if (ext == ".svg")
        return "image/svg+xml";

    if (ext == ".ico")
        return "image/vnd.microsoft.icon";

    if (ext == ".txt")
        return "text/plain";

    return "application/octet-stream";
}
// Binary File Reader
bool read_binary_file(const fs::path &path,std::vector<char> &out_data){
    std::ifstream input_file(path, std::ios::binary | std::ios::ate);

    if (!input_file.is_open()){
        return false;
    }

    std::streamsize size = input_file.tellg();
    if (input_file.fail() == true || size < 0)
    {
        return false;
    }

    input_file.seekg(0, std::ios::beg);
    out_data.resize(static_cast<std::size_t>(size));

    if(size == 0){
        return true;
    }

    return static_cast<bool>(input_file.read(out_data.data(), size));
}
// Main Handler
void handle_local_request(const SocketGuard &client_sock, const HttpRequest &req)
{
    fs::path safe_path = resolve_path(req.uri);

    std::error_code ec;
    if (safe_path.empty() || !fs::exists(safe_path, ec) || !fs::is_regular_file(safe_path, ec))
    {
        log_event("404 Not Found", req.uri);
        client_sock.send_all(build_error_response(404, "Not Found", "The requested file was not found"));
        return;
    }

    std::vector<char> body_bytes = {};
    if (!read_binary_file(safe_path, body_bytes))
    {
        log_event("404 Not Found", req.uri);
        client_sock.send_all(build_error_response(404, "Not Found", "The requested file was not found"));
        return;
    }

    std::string mime_type = get_mime_type(safe_path);

    std::ostringstream header_stream;
    header_stream << "HTTP/1.1 200 OK\r\n"
                  << "Content-Type: " << mime_type << "\r\n"
                  << "Content-Length: " << body_bytes.size() << "\r\n"
                  << "Connection: close\r\n"
                  << "\r\n";
    std::string header = header_stream.str();

    client_sock.send_all(header);
    if (!body_bytes.empty()){
        client_sock.send_all(body_bytes.data(),body_bytes.size());
    }
    log_event("200 OK",req.uri + "(" + mime_type + ")");
}