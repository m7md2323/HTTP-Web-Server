#include "logger.hpp"
#include <mutex>
#include <thread>
#include <iostream>

static std::mutex mtx;

void log_event(const std::string &tag, const std::string &detail)
{
    std::lock_guard<std::mutex> lock(mtx);
    std::cout << '[' << tag << "] " << detail << '\n';
}