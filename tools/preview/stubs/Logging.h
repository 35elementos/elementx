#pragma once
#include <string>
#include <cstdio>
// Host preview: LOG_* go to stderr only when PREVIEW_LOG is defined.
#ifdef PREVIEW_LOG
#define LOG_ERR(origin, format, ...) std::fprintf(stderr, "[ERR %s] " format "\n", origin, ##__VA_ARGS__)
#define LOG_INF(origin, format, ...) std::fprintf(stderr, "[INF %s] " format "\n", origin, ##__VA_ARGS__)
#define LOG_DBG(origin, format, ...) std::fprintf(stderr, "[DBG %s] " format "\n", origin, ##__VA_ARGS__)
#else
namespace logging_stub { inline void sink(const char*, ...) {} }
#define LOG_ERR(origin, format, ...) logging_stub::sink(origin, format __VA_OPT__(, ) __VA_ARGS__)
#define LOG_INF(origin, format, ...) logging_stub::sink(origin, format __VA_OPT__(, ) __VA_ARGS__)
#define LOG_DBG(origin, format, ...) logging_stub::sink(origin, format __VA_OPT__(, ) __VA_ARGS__)
#endif
inline std::string getLastLogs() { return {}; }
inline void clearLastLogs() {}
