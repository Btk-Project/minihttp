#pragma once

#include <minihttp/headers.hpp>
#include <minihttp/method.hpp>
#include <minihttp/url.hpp>

namespace minihttp::client {

/**
 * @brief The Http request send to the server
 * 
 */
class Request {
private:
    Method mMethod;
    Url    mUrl;
};

} // namespace minihttp::client