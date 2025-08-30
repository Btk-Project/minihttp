add_rules("mode.debug", "mode.release")
add_repositories("btk-repo https://github.com/Btk-Project/xmake-repo.git")
add_requires("ilias dev")
set_languages("c++latest")

add_includedirs("./include")

target("minihttp")
    add_packages("ilias")
    set_kind("headeronly")
target_end()

target("test_url_stream")
    set_kind("binary")
    add_files("tests/url_stream.cpp")
    add_packages("ilias")
target_end()