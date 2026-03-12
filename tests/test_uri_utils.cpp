#include "uri_utils.hpp"
#include <gtest/gtest.h>

TEST(UriUtils, PathToUri_WindowsAbsolute_ProducesForwardSlashesAndOneScheme)
{
#if !defined(_WIN32) && !defined(_WIN64)
    GTEST_SKIP() << "Windows path format";
#endif
    std::string path = "E:\\fixtures\\subfolder\\ref.usda";
    std::string uri = pathToUri(path);
    EXPECT_EQ(uri.substr(0, 8), "file:///");
    EXPECT_NE(uri.find("E:"), std::string::npos) << "drive letter should be uppercase";
    EXPECT_EQ(uri.find('\\'), std::string::npos) << "URI must not contain backslashes";
    EXPECT_NE(uri.find('/'), std::string::npos) << "path part should use forward slashes";
    EXPECT_NE(uri.find("ref.usda"), std::string::npos);
}

TEST(UriUtils, PathToUri_WindowsLowercaseDrive_BecomesUppercase)
{
#if !defined(_WIN32) && !defined(_WIN64)
    GTEST_SKIP() << "Windows path format";
#endif
    std::string path = "e:\\a\\b.usda";
    std::string uri = pathToUri(path);
    EXPECT_EQ(uri.substr(0, 10), "file:///E:") << "drive should be uppercased in URI";
}

TEST(UriUtils, PathToUri_NoDoublePathInUri)
{
#if !defined(_WIN32) && !defined(_WIN64)
    GTEST_SKIP() << "Windows path format";
#endif
    /* Regression: client must not see something that gets concatenated as
     * workspace + path producing E:\workspace\e:\other\file.usda. The URI must
     * be file:///E:/other/... with exactly one drive letter (after file:///). */
    std::string path = "E:\\other\\project\\file.usda";
    std::string uri = pathToUri(path);
    EXPECT_EQ(uri.substr(0, 8), "file:///");
    /* After "file:///", we must have exactly one colon (the drive letter). */
    size_t pathStart = 8u;
    size_t firstColon = uri.find(':', pathStart);
    ASSERT_NE(firstColon, std::string::npos) << "path part should contain drive letter";
    size_t secondColon = uri.find(':', firstColon + 1);
    EXPECT_EQ(secondColon, std::string::npos) << "path must not contain second drive (concat bug)";
}

TEST(UriUtils, UriToPath_Roundtrip)
{
#if defined(_WIN32) || defined(_WIN64)
    std::string path = "E:\\fixtures\\subfolder\\ref.usda";
#else
    std::string path = "/fixtures/subfolder/ref.usda";
#endif
    std::string uri = pathToUri(path);
    std::string back = uriToPath(uri);
    EXPECT_NE(back.find("ref.usda"), std::string::npos);
    EXPECT_NE(back.find("fixtures"), std::string::npos);
}
