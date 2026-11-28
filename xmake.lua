add_rules("mode.debug", "mode.release")
add_repositories("btk-repo https://github.com/Btk-Project/xmake-repo.git")
add_requires("ilias dev", {config = {modules = true}})
set_languages("c++latest")
set_encodings("utf-8")

add_rules("plugin.compile_commands.autoupdate", {lsp = "clangd", outputdir = "./build"})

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
end

if has_config("deflate") then
    add_requires("zlib")
end

-- Core lib
target("minihttp")
    add_packages("ilias", {public = true})
    add_includedirs("src")
    add_files("src/**.cpp")
    add_files("src/**.cppm")
    
    -- Require zlib...
    if has_config("deflate") then
        add_packages("zlib")
    end

    -- Testing...
    if has_config("dev") then
        add_defines("MINIHTTP_USE_LOG")
        add_packages("gtest", "spdlog")
        add_files("tests/**.cpp")
        add_tests("test")
        set_kind("binary")
    else
        set_kind("static")
    end
target_end()