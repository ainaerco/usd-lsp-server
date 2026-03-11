#include "text_utils.hpp"
#include <gtest/gtest.h>

TEST(TextUtils, PositionToOffset_OffsetToPoint_AsciiRoundTrip)
{
    std::string text = "line0\nline1\nline2";
    for(int line = 0; line <= 2; ++line)
    {
        std::size_t lineStart = (line == 0) ? 0 : text.find('\n', 0) + 1;
        if(line == 1)
            lineStart = 6;
        if(line == 2)
            lineStart = 12;
        for(int col = 0; col <= 5; ++col)
        {
            std::size_t off = positionToOffset(text, line, col);
            auto [row, column] = offsetToPoint(text, off);
            EXPECT_EQ(row, line) << "line=" << line << " col=" << col;
            EXPECT_EQ(column, col) << "line=" << line << " col=" << col;
        }
    }
}

TEST(TextUtils, PositionToOffset_OffsetToPoint_Utf8CodePoints)
{
    // "café" = c a f é (4 code points; é is U+00E9, 2 bytes in UTF-8)
    std::string text = u8"caf\u00e9";
    ASSERT_EQ(text.size(), 5u);
    std::size_t off0 = positionToOffset(text, 0, 0);
    std::size_t off1 = positionToOffset(text, 0, 1);
    std::size_t off4 = positionToOffset(text, 0, 4);
    EXPECT_EQ(off0, 0u);
    EXPECT_EQ(off1, 1u);
    EXPECT_EQ(off4, 5u); // after last character (é is 2 bytes)
    auto [r0, c0] = offsetToPoint(text, 0);
    auto [r4, c4] = offsetToPoint(text, 5);
    EXPECT_EQ(r0, 0);
    EXPECT_EQ(c0, 0);
    EXPECT_EQ(r4, 0);
    EXPECT_EQ(c4, 4);
}

TEST(TextUtils, OffsetToPoint_Utf8ColumnIsCodePointCount)
{
    // One 2-byte character at column 0: column count from line start = 1
    std::string text = u8"\u00e9"; // é
    auto [row, col] = offsetToPoint(text, 2);
    EXPECT_EQ(row, 0);
    EXPECT_EQ(col, 1);
}

TEST(TextUtils, ApplyEdits_Utf8PreservesPositions)
{
    // "aéb" -> replace "é" (column 1-2 in code points) with "x"
    std::string oldText = u8"a\u00e9b";
    TextEdit edit;
    edit.startLine = 0;
    edit.startColumn = 1;
    edit.endLine = 0;
    edit.endColumn = 2;
    edit.newText = "x";
    auto [newText, applied] = applyEdits(oldText, {edit});
    EXPECT_EQ(newText, "axb");
    EXPECT_EQ(applied.size(), 1u);
}
