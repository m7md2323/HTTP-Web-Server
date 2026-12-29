#include "logger.hpp"
#include <mutex>
#include <iostream>

// Shared mutex so concurrent worker threads don't interleave log lines
static std::mutex mtx;

void log_event(const std::string &tag, const std::string &detail)
{
    std::lock_guard<std::mutex> lock(mtx);
    std::cout << '[' << tag << "] " << detail << std::endl;
}