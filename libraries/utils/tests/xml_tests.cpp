#include <gtest/gtest.h>
#include "xml.h"

TEST(XmlParserTest, ParsesWellFormedDocument)
{
    xml_ptr root = load_xml_from_text("<root a=\"1\"><child>text</child><empty/></root>");
    ASSERT_TRUE(root);
    EXPECT_EQ(std::string(root->get_type()), "root");
    EXPECT_EQ(std::string(root->get_attribute("a")), "1");
    ASSERT_EQ(root->get_child_count(), 2u);
    xml_ptr child = root->find_child("child");
    ASSERT_TRUE(child);
    EXPECT_EQ(std::string(child->get_content()), "text");
    EXPECT_TRUE(root->find_child("empty"));
}

TEST(XmlParserTest, StructuralErrorsReturnNull)
{
    testing::internal::CaptureStderr();
    EXPECT_FALSE(load_xml_from_text(""));
    EXPECT_FALSE(load_xml_from_text("<a/><b/>"));
    testing::internal::GetCapturedStderr();
}

TEST(XmlParserTest, SyntaxErrorsReturnNullInsteadOfThrowing)
{
    const char* inputs[] = {
        "<a></b>",          // mismatched closing tag
        "<a x=1/>",         // unquoted attribute value
        "<a x=\"1></a>",    // unterminated attribute value
        "<a x/>",           // attribute without '='
        "</a>",             // closing tag with no open element
        "<a><",             // truncated after '<'
        "<>",               // empty tag name
    };
    for (const char* input : inputs)
    {
        SCOPED_TRACE(input);
        testing::internal::CaptureStderr();
        xml_ptr root;
        EXPECT_NO_THROW(root = load_xml_from_text(input));
        const std::string err = testing::internal::GetCapturedStderr();
        EXPECT_FALSE(root);
        EXPECT_NE(err.find("Line "), std::string::npos) << err;
    }
}
