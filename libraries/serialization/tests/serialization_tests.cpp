#include <gtest/gtest.h>
#include <cstdio>
#include <filesystem>
#include "serialization.h"
#include "types.h"

TEST(SerializationTest, StringRoundTrip)
{
    const Point original{7, -3};
    const xstring text = serialize_to_string(original);
    EXPECT_NE(text.find("<obj"), std::string::npos) << text;
    EXPECT_NE(text.find("<x>7</x>"), std::string::npos) << text;
    EXPECT_NE(text.find("<y>-3</y>"), std::string::npos) << text;
    EXPECT_EQ(deserialize_from_string<Point>(text), original);
}

TEST(SerializationTest, StringAndFileFormatsAreInterchangeable)
{
    const Point original{1, 2};
    const auto path = std::filesystem::temp_directory_path() / "tide_serialization_test.xml";
    serialize_to_file(xstring(path.string()), original);
    std::ifstream in(path);
    std::stringstream buffer;
    buffer << in.rdbuf();
    in.close();
    std::remove(path.string().c_str());

    EXPECT_EQ(deserialize_from_string<Point>(xstring(buffer.str())), original);
    EXPECT_EQ(std::string(serialize_to_string(original)), buffer.str());
}
