#pragma once

#include <minihttp/headers.hpp>
#include <minihttp/url.hpp>
#include <ilias/io.hpp>

namespace minihttp::client {

/**
 * @brief The HTTP response.
 * 
 */
class Response final : public ilias::ReadableExt<Response> {

};

} // namespace minihttp::client