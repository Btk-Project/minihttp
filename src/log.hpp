#pragma once

#if defined(MINIHTTP_USE_LOG)
    #include <spdlog/spdlog.h>
    #define MINIHTTP_INFO(...) SPDLOG_INFO(__VA_ARGS__)
    #define MINIHTTP_WARN(...) SPDLOG_WARN(__VA_ARGS__)
    #define MINIHTTP_ERROR(...) SPDLOG_ERROR(__VA_ARGS__)
    #define MINIHTTP_CRITICAL(...) SPDLOG_CRITICAL(__VA_ARGS__)
#else
    #define MINIHTTP_INFO(...) do { } while(0)
    #define MINIHTTP_WARN(...) do { } while(0)
    #define MINIHTTP_ERROR(...) do { } while(0)
    #define MINIHTTP_CRITICAL(...) do { } while(0)
#endif