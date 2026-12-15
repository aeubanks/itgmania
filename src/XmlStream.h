#ifndef XML_STREAM_H
#define XML_STREAM_H

#include <cassert>
#include <string>
#include <string_view>
#include <vector>

class RageFileBasic;

/**
 * @brief Zero-copy pull parser over an in-memory XML buffer.
 *
 * String views returned for tag names, attribute names/values, and text are
 * borrowed from the input buffer (fast path) or from an internal scratch
 * buffer when XML entities are unescaped. Borrowed views from unescaped values
 * remain valid until the next attribute or text read on this reader.
 */
class XmlReader {
 public:
  explicit XmlReader(std::string_view data);
  explicit XmlReader(const char* data)
      : XmlReader(std::string_view(data != nullptr ? data : "")) {}
  explicit XmlReader(const std::string& data)
      : XmlReader(std::string_view(data)) {}
  XmlReader(const std::string&&) = delete;

  // Advances to the document root element's start tag.
  // Returns false on empty input (no error) or on a parse error.
  bool NextRoot();

  // Reads the next attribute on the current start tag.
  // Returns false when no attributes remain or on error.
  bool NextAttribute(std::string_view& name_out, std::string_view& value_out);

  // Finishes the current start tag.
  // Returns true if the element has a body (<Tag ...>...</Tag>), or false if
  // self-closing (<Tag .../>) or on error.
  bool EnterElement();

  // Advances to the next child element of the currently entered element.
  // If called while positioned at an unentered sibling's start tag, skips that
  // sibling first. Consumes the parent's closing tag and returns false when no
  // more children remain (or on error).
  bool NextChild();

  // Reads trimmed, entity-unescaped text immediately following an entered
  // element's '>' up to the next '<'. Must be called after EnterElement()
  // returns true.
  bool ReadLeadingText(std::string_view& text_out);

  // Consumes the current element (start tag, text content, and closing tag)
  // and outputs its trimmed, entity-unescaped text. Self-closing elements
  // yield an empty string view.
  bool ReadText(std::string_view& text_out);
  bool ReadText(std::string& text_out);
  bool ReadInt(int& out);
  bool ReadUnsigned(unsigned& out);
  bool ReadFloat(float& out);
  bool ReadBool(bool& out);

  // Consumes the current unentered element and all of its descendants.
  bool SkipElement();

  std::string_view Name() const { return current_name_; }
  bool HasError() const { return state_ == State::Error; }
  const std::string& GetError() const { return error_; }

  // Unescapes XML entities (&amp;, &quot;, &apos;, &lt;, &gt;,
  // case-insensitive). Returns `raw` directly without touching `scratch` when
  // no known entity is present.
  static std::string_view Unescape(std::string_view raw, std::string& scratch);
  static int ParseInt(std::string_view s, int fallback = 0);
  static unsigned ParseUnsigned(std::string_view s, unsigned fallback = 0);
  static float ParseFloat(std::string_view s, float fallback = 0.0f);
  static bool ParseBool(std::string_view s);

 private:
  enum class State {
    BeforeRoot,
    InStartTag,
    InElement,
    Done,
    Error,
  };

  enum class MetaResult {
    None,
    Skipped,
    Error,
  };

  bool SetError(std::string msg);
  MetaResult TrySkipMetaTag();
  bool SkipComment();
  bool SkipProcessingInstruction();
  bool SkipDeclaration();
  bool ParseOpenTagName();
  bool ParseNextAttribute(
      std::string_view& name_out, std::string_view& raw_value_out,
      bool& has_more);
  void SkipAsciiWhitespace();

  std::string_view data_;
  size_t pos_ = 0;
  State state_ = State::BeforeRoot;
  std::string_view current_name_;
  std::vector<std::string_view> open_tags_;
  std::string scratch_;
  std::string error_;
};

/**
 * @brief Buffered streaming XML writer.
 *
 * Writes formatted XML matching XmlFileUtil conventions into an internal
 * buffer, flushing chunks to a RageFileBasic when constructed with a file, or
 * accumulating in memory for TakeString().
 */
class XmlWriter {
 public:
  explicit XmlWriter(bool write_tabs = true);
  explicit XmlWriter(RageFileBasic& file, bool write_tabs = true);

  void WriteHeader(std::string_view stylesheet = {});
  void WriteNewline();

  void BeginElement(std::string_view name);
  void EndElement();

  template <typename T>
  void Attr(std::string_view name, const T& value) {
    assert(!stack_.empty() && stack_.back().start_tag_open);
    buf_.push_back(' ');
    buf_.append(name.data(), name.size());
    buf_.append("='");
    AppendValue(value);
    buf_.push_back('\'');
  }

  template <typename T>
  void Text(const T& value) {
    PrepareText();
    AppendValue(value);
    MaybeFlush();
  }

  template <typename T>
  void Element(std::string_view name, const T& value) {
    CloseParentStartTag();
    AppendIndent(stack_.size());
    buf_.push_back('<');
    buf_.append(name.data(), name.size());
    buf_.push_back('>');
    AppendValue(value);
    buf_.append("</");
    buf_.append(name.data(), name.size());
    buf_.push_back('>');
    MaybeFlush();
  }

  bool Flush();
  std::string TakeString();

 private:
  struct OpenElement {
    std::string name;
    bool start_tag_open;
    bool has_children;
  };

  static constexpr size_t kFlushThreshold = 64 * 1024;

  void CloseParentStartTag();
  void AppendIndent(size_t depth);
  void AppendValue(std::string_view value);
  void AppendValue(const char* value);
  void AppendValue(int value);
  void AppendValue(unsigned value);
  void AppendValue(float value);
  void AppendValue(bool value);
  void PrepareText();
  void MaybeFlush();
  void FlushBuffer();

  RageFileBasic* file_ = nullptr;
  bool write_tabs_ = true;
  bool ok_ = true;
  std::string buf_;
  std::vector<OpenElement> stack_;
};

#endif
