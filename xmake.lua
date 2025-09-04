add_rules("mode.debug", "mode.release")
add_repositories("btk-repo https://github.com/Btk-Project/xmake-repo.git")
add_requires("ilias dev")
set_languages("c++latest")

add_rules("plugin.compile_commands.autoupdate", {lsp = "clangd", outputdir = ".vscode"})

add_includedirs("./include")

target("minihttp")
    add_packages("ilias")
    set_kind("headeronly")
target_end()

target("test_url_stream")
    set_default(false)
    set_kind("binary")
    add_files("tests/url_stream.cpp")
    add_packages("ilias")
target_end()

target("test_h1_client")
    set_default(false)
    set_kind("binary")
    add_files("tests/h1_client.cpp")
    add_packages("ilias")
target_end()

target("test_h1_server")
    set_default(false)
    set_kind("binary")
    add_files("tests/h1_server.cpp")
    add_packages("ilias")
target_end()