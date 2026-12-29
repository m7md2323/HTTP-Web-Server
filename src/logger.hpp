#pragma once

#include <string>

// Prints a thread-safe "[tag] detail" event line to stdout
void log_event(const std::string &tag, const std::string &detail);
