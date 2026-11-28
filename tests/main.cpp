#include <ilias/macros.hpp>
#include <gtest/gtest.h>

import ilias;
import std;

int ilias_main(int argc, char **argv) {
    ::testing::InitGoogleTest(&argc, argv);
    co_return RUN_ALL_TESTS();
}