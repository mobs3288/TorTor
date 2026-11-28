#include "support/test_framework.hpp"

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
#if defined(TORTOR_USE_GTEST)
    ::testing::InitGoogleTest(&argc, argv);
#endif
    return RUN_ALL_TESTS();
}
