add_rules("mode.debug", "mode.release")
add_repositories("btk-repo https://github.com/Btk-Project/xmake-repo.git")
add_requires("ilias dev", {config = {modules = true}})
set_languages("c++latest")
set_encodings("utf-8")

add_rules("plugin.compile_commands.autoupdate", {lsp = "clangd", outputdir = "./build"})

add_includedirs("./include")

-- Compression & decompression
option("gzip")
    set_default(true)
    set_showmenu(true)
    set_description("Enable gzip compression / decompression in transport")
option_end()

-- Testing
option("dev")
    set_default(false)
    set_showmenu(true)
    set_description("Enable development mode")
option_end()

-- Used for logging and testing
if has_config("dev") then
    add_requires("gtest")
    add_requires("spdlog", {configs = {std_format = true, header_only = false} })
    add_packages("spdlog")
    add_defines("MINIHTTP_USE_LOG")
end

if has_config("deflate") then
    add_requires("zlib")
end

-- Core lib
target("minihttp")
    add_packages("ilias", {public = true})
    add_files("src/**.cpp")
    set_kind("static")
    
    -- Require zlib...
    if has_config("gzip") then
        add_packages("zlib")
    end
target_end()


-- Testing
if has_config("dev") then
    target("test_url_stream")
        add_tests("test_url_stream")
        set_default(false)
        set_kind("binary")
        add_files("tests/url_stream.cpp")
        add_deps("minihttp")
    target_end()

    target("test_h1_client")
        add_tests("test_h1")
        set_default(false)
        set_kind("binary")
        add_files("tests/h1_client.cpp")
        add_deps("minihttp")
    target_end()

    target("test_h1_server")
        set_default(false)
        set_kind("binary")
        add_files("tests/h1_server.cpp")
        add_deps("minihttp")
    target_end()

    target("test_router")
        set_default(false)
        set_kind("binary")
        add_files("tests/router.cpp")
        add_deps("minihttp")
    target_end()

    target("test_ws_client")
        set_default(false)
        set_kind("binary")
        add_files("tests/ws_client.cpp")
        add_deps("minihttp")
    target_end()

    target("test_client")
        set_default(false)
        set_kind("binary")
        add_files("tests/client.cpp")
        add_deps("minihttp")
        add_packages("ilias", "gtest")
    target_end()

    target("test_url")
        add_tests("test_url")
        set_default(false)
        set_kind("binary")
        add_files("tests/url.cpp")
        add_deps("minihttp")
        add_packages("ilias", "gtest")
    target_end()

end