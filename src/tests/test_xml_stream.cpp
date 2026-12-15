#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "RageFileDriverMemory.h"
#include "XmlFile.h"
#include "XmlFileUtil.h"
#include "XmlStream.h"

namespace {

class FailingFile : public RageFileObj {
 public:
  explicit FailingFile(bool fail_write, bool fail_flush)
      : fail_write_(fail_write), fail_flush_(fail_flush) {}
  int GetFileSize() const override { return 0; }

 protected:
  int ReadInternal(void*, size_t) override { return 0; }
  int WriteInternal(const void*, size_t) override {
    return fail_write_ ? -1 : 0;
  }
  int FlushInternal() override { return fail_flush_ ? -1 : 0; }

 private:
  bool fail_write_;
  bool fail_flush_;
};

struct UnescapeCase {
  const char* input;
  const char* expected;
  bool expect_zero_copy;
};

class XmlUnescapeTest : public ::testing::TestWithParam<UnescapeCase> {};

TEST_P(XmlUnescapeTest, MatchesExpected) {
  const UnescapeCase& tc = GetParam();
  std::string_view input(tc.input);
  std::string scratch = "untouched";
  std::string_view actual = XmlReader::Unescape(input, scratch);
  EXPECT_EQ(actual, tc.expected);
  if (tc.expect_zero_copy) {
    EXPECT_EQ(actual.data(), input.data());
    EXPECT_EQ(scratch, "untouched");
  }
}

INSTANTIATE_TEST_SUITE_P(
    Cases, XmlUnescapeTest,
    ::testing::Values(
        UnescapeCase{"", "", true},
        UnescapeCase{"plain text 日本語", "plain text 日本語", true},
        UnescapeCase{"R&B & Jazz", "R&B & Jazz", true},
        UnescapeCase{"&foo; &nbsp; &#123; &;", "&foo; &nbsp; &#123; &;", true},
        UnescapeCase{"&&&&&&&&", "&&&&&&&&", true},
        UnescapeCase{"&amp;&quot;&apos;&lt;&gt;", "&\"'<>", false},
        UnescapeCase{"&AMP;&QUOT;&Apos;&Lt;&gT;", "&\"'<>", false},
        UnescapeCase{"&&amp;a&b&lt;c", "&&a&b<c", false},
        UnescapeCase{"&amp;lt;", "&lt;", false}));

struct ErrorCase {
  const char* name;
  const char* xml;
};

class XmlErrorTest : public ::testing::TestWithParam<ErrorCase> {};

TEST_P(XmlErrorTest, ReportsParseError) {
  const ErrorCase& tc = GetParam();
  XNode node;
  std::string error;
  XmlFileUtil::Load(&node, tc.xml, error);
  EXPECT_FALSE(error.empty()) << "Expected error for case: " << tc.name;
}

INSTANTIATE_TEST_SUITE_P(
    MalformedInputs, XmlErrorTest,
    ::testing::Values(
        ErrorCase{"UnterminatedComment", "<!-- nope"},
        ErrorCase{"UnterminatedCommentInChild", "<Root><!-- nope</Root>"},
        ErrorCase{"UnterminatedPI", "<?xml version='1.0'"},
        ErrorCase{"UnterminatedDecl", "<!DOCTYPE foo"},
        ErrorCase{"MismatchedCloseTag", "<Root><Child/></Wrong>"},
        ErrorCase{"UnclosedRoot", "<Root>hello"},
        ErrorCase{"UnclosedAfterChild", "<Root><Child/>"},
        ErrorCase{"MissingAttrQuote", "<Root a='unterminated/>"},
        ErrorCase{"MalformedSelfClose", "<Root / >"},
        ErrorCase{"UnexpectedCloseAtRoot", "</Root>"},
        ErrorCase{"EmptyTagName", "<>"}, ErrorCase{"TruncatedTagName", "<Root"},
        ErrorCase{"TruncatedCloseTag", "<Root></Root"},
        ErrorCase{"TrailingJunkInCloseTag", "<Root></Root extra>"},
        ErrorCase{"AttrAtEof", "<Root attr="}));

static_assert(!std::is_constructible_v<XmlReader, std::string&&>);

TEST(XmlStream, NumericHelpers) {
  EXPECT_EQ(XmlReader::ParseInt("42"), 42);
  EXPECT_EQ(XmlReader::ParseInt("-17"), -17);
  EXPECT_EQ(XmlReader::ParseInt(" +9 "), 9);
  EXPECT_EQ(XmlReader::ParseInt("+-5"), 0);
  EXPECT_EQ(XmlReader::ParseInt(""), 0);
  EXPECT_EQ(XmlReader::ParseInt("abc", -1), -1);
  EXPECT_EQ(XmlReader::ParseInt("99999999999999999999", -1), -1);

  EXPECT_EQ(XmlReader::ParseUnsigned("0"), 0u);
  EXPECT_EQ(XmlReader::ParseUnsigned("12345"), 12345u);
  EXPECT_EQ(XmlReader::ParseUnsigned("0x1A"), 26u);
  EXPECT_EQ(XmlReader::ParseUnsigned("0Xff"), 255u);
  EXPECT_EQ(XmlReader::ParseUnsigned("-1", 7u), 7u);
  EXPECT_EQ(XmlReader::ParseUnsigned("bad", 9u), 9u);

  EXPECT_FLOAT_EQ(XmlReader::ParseFloat("3.25"), 3.25f);
  EXPECT_FLOAT_EQ(XmlReader::ParseFloat(" -0.5 "), -0.5f);
  EXPECT_FLOAT_EQ(XmlReader::ParseFloat("1e3"), 1000.0f);
  EXPECT_FLOAT_EQ(XmlReader::ParseFloat("inf"), 0.0f);
  EXPECT_FLOAT_EQ(XmlReader::ParseFloat("-inf"), 0.0f);
  EXPECT_FLOAT_EQ(XmlReader::ParseFloat("nan"), 0.0f);
  EXPECT_FLOAT_EQ(XmlReader::ParseFloat("1e500"), 0.0f);
  EXPECT_FLOAT_EQ(XmlReader::ParseFloat(""), 0.0f);
  EXPECT_FLOAT_EQ(XmlReader::ParseFloat("nope"), 0.0f);
  // Longer than stack buffer (64 bytes).
  std::string long_float = "0." + std::string(70, '0') + "1";
  EXPECT_FLOAT_EQ(XmlReader::ParseFloat(long_float), 0.0f);
  std::string long_valid = std::string(70, '0') + "1.5";
  EXPECT_FLOAT_EQ(XmlReader::ParseFloat(long_valid), 1.5f);

  EXPECT_TRUE(XmlReader::ParseBool("1"));
  EXPECT_TRUE(XmlReader::ParseBool("-1"));
  EXPECT_FALSE(XmlReader::ParseBool("0"));
  EXPECT_FALSE(XmlReader::ParseBool(""));
  EXPECT_FALSE(XmlReader::ParseBool("abc"));
}

TEST(XmlStream, ReaderParsesPrologAttributesUtf8AndSkipsSubtrees) {
  const std::string xml =
      "<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\r\n"
      "<?xml-stylesheet type=\"text/xsl\" href=\"Stats.xsl\"?>\r\n"
      "<!DOCTYPE Stats [ <!ELEMENT Stats ANY> ]>\r\n"
      "<!-- leading comment -->\r\n"
      "<Stats a=\"  &amp;val  \" b='it&apos;s' c=Songs/Pack/Song flag>\r\n"
      "\t<Name> \xC2\xA0日本語\xC2\xA0 </Name>\r\n"
      "\t<Unknown x=\"1\"><Nested><Deep>skip</Deep></Nested></Unknown>\r\n"
      "\t<AutoSkipped><Child/></AutoSkipped>\r\n"
      "\t<Nums>\r\n"
      "\t\t<I>-42</I>\r\n"
      "\t\t<U>100</U>\r\n"
      "\t\t<F>0.75</F>\r\n"
      "\t\t<B>1</B>\r\n"
      "\t\t<SelfClose/>\r\n"
      "\t</Nums>\r\n"
      "</Stats>\r\n";

  XmlReader reader(xml);
  ASSERT_TRUE(reader.NextRoot());
  EXPECT_EQ(reader.Name(), "Stats");

  std::vector<std::pair<std::string, std::string>> attrs;
  std::string_view k;
  std::string_view v;
  while (reader.NextAttribute(k, v)) {
    attrs.emplace_back(std::string(k), std::string(v));
  }
  ASSERT_FALSE(reader.HasError());
  ASSERT_EQ(attrs.size(), 4u);
  EXPECT_EQ(attrs[0], std::make_pair(std::string("a"), std::string("&val")));
  EXPECT_EQ(attrs[1], std::make_pair(std::string("b"), std::string("it's")));
  EXPECT_EQ(
      attrs[2],
      std::make_pair(std::string("c"), std::string("Songs/Pack/Song")));
  EXPECT_EQ(attrs[3], std::make_pair(std::string("flag"), std::string("")));

  ASSERT_TRUE(reader.EnterElement());
  std::string name;
  int i_val = 0;
  unsigned u_val = 0;
  float f_val = 0.0f;
  bool b_val = false;
  std::string self_close = "nonempty";

  while (reader.NextChild()) {
    if (reader.Name() == "Name") {
      ASSERT_TRUE(reader.ReadText(name));
    } else if (reader.Name() == "Unknown") {
      ASSERT_TRUE(reader.SkipElement());
    } else if (reader.Name() == "AutoSkipped") {
      // Intentionally unconsumed; NextChild() skips it automatically.
    } else if (reader.Name() == "Nums") {
      ASSERT_TRUE(reader.EnterElement());
      while (reader.NextChild()) {
        if (reader.Name() == "I") {
          ASSERT_TRUE(reader.ReadInt(i_val));
        } else if (reader.Name() == "U") {
          ASSERT_TRUE(reader.ReadUnsigned(u_val));
        } else if (reader.Name() == "F") {
          ASSERT_TRUE(reader.ReadFloat(f_val));
        } else if (reader.Name() == "B") {
          ASSERT_TRUE(reader.ReadBool(b_val));
        } else if (reader.Name() == "SelfClose") {
          ASSERT_TRUE(reader.ReadText(self_close));
        }
      }
    }
  }
  EXPECT_FALSE(reader.HasError()) << reader.GetError();
  EXPECT_EQ(name, "\xC2\xA0日本語\xC2\xA0");
  EXPECT_EQ(i_val, -42);
  EXPECT_EQ(u_val, 100u);
  EXPECT_FLOAT_EQ(f_val, 0.75f);
  EXPECT_TRUE(b_val);
  EXPECT_EQ(self_close, "");
}

TEST(XmlStream, WriterExactFormattingAndTypedOverloads) {
  XmlWriter w(/*write_tabs=*/true);
  w.WriteHeader("Lua.xsl");
  w.BeginElement("Root");
  w.Attr("str", "a&b'c\"<d>");
  w.Attr("i", -5);
  w.Attr("u", 7u);
  w.Attr("f", 1.5f);
  w.Attr("b", true);
  w.Element("Literal", "hello");  // must bind const char*, not bool
  w.Element("Int", 123);
  w.Element("Unsigned", 456u);
  w.Element("Float", 0.25f);
  w.Element("Bool", false);
  w.BeginElement("Empty");
  w.EndElement();
  w.BeginElement("EmptyText");
  w.Text("");
  w.EndElement();
  w.EndElement();
  w.WriteNewline();

  const std::string expected =
      "<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\r\n"
      "<?xml-stylesheet type=\"text/xsl\" href=\"Lua.xsl\"?>\r\n"
      "\r\n<Root str='a&amp;b&apos;c&quot;&lt;d&gt;' i='-5' u='7'"
      " f='1.500000' b='1'>"
      "\r\n\t<Literal>hello</Literal>"
      "\r\n\t<Int>123</Int>"
      "\r\n\t<Unsigned>456</Unsigned>"
      "\r\n\t<Float>0.250000</Float>"
      "\r\n\t<Bool>0</Bool>"
      "\r\n\t<Empty/>"
      "\r\n\t<EmptyText></EmptyText>"
      "\r\n</Root>\r\n";
  EXPECT_EQ(w.TakeString(), expected);
}

TEST(XmlStream, WriterFlushesChunksAndPropagatesErrors) {
  RageFileObjMem mem;
  XmlWriter w(mem, /*write_tabs=*/false);
  w.BeginElement("Items");
  for (int i = 0; i < 4000; ++i) {
    w.Element("Item", "0123456789abcdef0123456789abcdef");
  }
  w.EndElement();
  ASSERT_TRUE(w.Flush());
  const std::string written = mem.GetString();
  EXPECT_GT(written.size(), 128u * 1024u);

  XmlReader reader(written);
  ASSERT_TRUE(reader.NextRoot());
  ASSERT_TRUE(reader.EnterElement());
  int count = 0;
  while (reader.NextChild()) {
    std::string_view text;
    ASSERT_TRUE(reader.ReadText(text));
    EXPECT_EQ(text, "0123456789abcdef0123456789abcdef");
    ++count;
  }
  EXPECT_FALSE(reader.HasError());
  EXPECT_EQ(count, 4000);

  FailingFile fail_write(/*fail_write=*/true, /*fail_flush=*/false);
  XmlWriter w_bad_write(fail_write);
  w_bad_write.BeginElement("X");
  w_bad_write.EndElement();
  EXPECT_FALSE(w_bad_write.Flush());

  FailingFile fail_flush(/*fail_write=*/false, /*fail_flush=*/true);
  XmlWriter w_bad_flush(fail_flush);
  w_bad_flush.BeginElement("X");
  w_bad_flush.EndElement();
  EXPECT_FALSE(w_bad_flush.Flush());
}

TEST(XmlFileUtil, TextAttributeParityAndFormatRoundTrip) {
  // Self-closing has no kTextAttribute; open/close always has kTextAttribute.
  const std::string xml =
      "<Root>"
      "<SelfClose a='1'/>"
      "<Empty></Empty>"
      "<Text>  a &amp; b  </Text>"
      "<Explicit __TEXT__='kept'><Child/></Explicit>"
      "</Root>";
  XNode root;
  std::string error;
  XmlFileUtil::Load(&root, xml, error);
  ASSERT_TRUE(error.empty()) << error;

  ASSERT_NE(root.GetAttr(XNode::kTextAttribute), nullptr);
  EXPECT_EQ(root.GetAttr(XNode::kTextAttribute)->GetValue<std::string>(), "");

  const XNode* self_close = root.GetChild("SelfClose");
  ASSERT_NE(self_close, nullptr);
  EXPECT_EQ(self_close->GetAttr(XNode::kTextAttribute), nullptr);

  const XNode* empty = root.GetChild("Empty");
  ASSERT_NE(empty, nullptr);
  ASSERT_NE(empty->GetAttr(XNode::kTextAttribute), nullptr);
  EXPECT_EQ(empty->GetAttr(XNode::kTextAttribute)->GetValue<std::string>(), "");

  std::string text;
  EXPECT_TRUE(root.GetChildValue("Text", text));
  EXPECT_EQ(text, "a & b");

  const XNode* explicit_node = root.GetChild("Explicit");
  ASSERT_NE(explicit_node, nullptr);
  EXPECT_EQ(
      explicit_node->GetAttr(XNode::kTextAttribute)->GetValue<std::string>(),
      "kept");

  // Programmatic XNode formatting matches legacy GetXML / SaveToFile exactly.
  XNode out("Stats");
  out.AppendAttr("ver", 1);
  out.AppendChild("Empty");
  out.AppendChild("Name", std::string("A < B"));
  XNode* mixed = out.AppendChild("Mixed");
  mixed->AppendChild("Sub");
  mixed->AppendAttr(XNode::kTextAttribute, std::string("tail"));

  const std::string expected_get_xml =
      "\r\n<Stats ver='1'>"
      "\r\n\t<Empty/>"
      "\r\n\t<Name>A &lt; B</Name>"
      "\r\n\t<Mixed>"
      "\r\n\t\t<Sub/>"
      "\r\n\t\ttail"
      "\r\n\t</Mixed>"
      "\r\n</Stats>";
  EXPECT_EQ(XmlFileUtil::GetXML(&out), expected_get_xml);

  RageFileObjMem mem;
  ASSERT_TRUE(XmlFileUtil::SaveToFile(&out, mem, "", /*write_tabs=*/false));
  const std::string expected_save =
      "<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\r\n"
      "\r\n<Stats ver='1'>"
      "\r\n<Empty/>"
      "\r\n<Name>A &lt; B</Name>"
      "\r\n<Mixed>"
      "\r\n<Sub/>"
      "\r\ntail"
      "\r\n</Mixed>"
      "\r\n</Stats>\r\n";
  EXPECT_EQ(mem.GetString(), expected_save);
}

TEST(XmlFileUtil, LoadNodeAndWriteNodeBridgeInsideStream) {
  XNode user_table("UserTable");
  user_table.AppendAttr("foo", std::string("bar & baz"));
  user_table.AppendChild("Nested", std::string("val"));

  XmlWriter writer(/*write_tabs=*/true);
  writer.BeginElement("Stats");
  writer.Element("Before", 1);
  XmlFileUtil::WriteNode(writer, &user_table);
  writer.Element("After", 2);
  writer.EndElement();

  const std::string xml = writer.TakeString();
  XmlReader reader(xml);
  ASSERT_TRUE(reader.NextRoot());
  ASSERT_TRUE(reader.EnterElement());

  int before = 0;
  int after = 0;
  XNode loaded_table;
  while (reader.NextChild()) {
    if (reader.Name() == "Before") {
      ASSERT_TRUE(reader.ReadInt(before));
    } else if (reader.Name() == "UserTable") {
      ASSERT_TRUE(XmlFileUtil::LoadNode(reader, loaded_table));
    } else if (reader.Name() == "After") {
      ASSERT_TRUE(reader.ReadInt(after));
    }
  }
  ASSERT_FALSE(reader.HasError()) << reader.GetError();
  EXPECT_EQ(before, 1);
  EXPECT_EQ(after, 2);
  EXPECT_EQ(loaded_table.GetName(), "UserTable");
  std::string foo;
  EXPECT_TRUE(loaded_table.GetAttrValue("foo", foo));
  EXPECT_EQ(foo, "bar & baz");
  std::string nested;
  EXPECT_TRUE(loaded_table.GetChildValue("Nested", nested));
  EXPECT_EQ(nested, "val");
}

TEST(XmlFileUtil, EmptyAndCommentOnlyInputsDoNotError) {
  XNode node("Prev");
  node.AppendChild("Child");
  std::string error;
  XmlFileUtil::Load(&node, "<!-- only comment -->", error);
  EXPECT_TRUE(error.empty());
  EXPECT_TRUE(node.ChildrenEmpty());

  error = "existing";
  XmlFileUtil::Load(&node, "<!-- unterminated", error);
  EXPECT_EQ(error, "existing");
}

}  // namespace
