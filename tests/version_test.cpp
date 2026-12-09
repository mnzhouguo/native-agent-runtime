#include "native_agent_runtime/version.hpp"

#include <gtest/gtest.h>

TEST(VersionTest, ReturnsExpectedString) {
    EXPECT_EQ(nar::version_string(), "0.1.0");
}

TEST(VersionTest, ComponentsAreConsistent) {
    EXPECT_EQ(nar::kVersionMajor, 0);
    EXPECT_EQ(nar::kVersionMinor, 1);
    EXPECT_EQ(nar::kVersionPatch, 0);
}
