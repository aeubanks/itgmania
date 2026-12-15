#include "XmlStream.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "RageFileBasic.h"
#include "global.h"

namespace {

inline bool IsAsciiSpace(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' ||
         c == '\f';
}

inline bool IsTagSpace(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

std::string_view TrimAscii(std::string_view s) {
  size_t start = 0;
  size_t end = s.size();
  while (start < end && IsAsciiSpace(s[start])) {
    ++start;
  }
  while (end > start && IsAsciiSpace(s[end - 1])) {
    --end;
  }
  return s.substr(start, end - start);
}

inline bool EqualAsciiLower(char a, char lower_b) {
  return (static_cast<unsigned char>(a) | 0x20u) ==
         static_cast<unsigned char>(lower_b);
}

char MatchEntity(std::string_view ent) {
  switch (ent.size()) {
    case 2:
      if (EqualAsciiLower(ent[0], 'l') && EqualAsciiLower(ent[1], 't')) {
        return '<';
      }
      if (EqualAsciiLower(ent[0], 'g') && EqualAsciiLower(ent[1], 't')) {
        return '>';
      }
      return '\0';
    case 3:
      if (EqualAsciiLower(ent[0], 'a') && EqualAsciiLower(ent[1], 'm') &&
          EqualAsciiLower(ent[2], 'p')) {
        return '&';
      }
      return '\0';
    case 4:
      if (EqualAsciiLower(ent[0], 'q') && EqualAsciiLower(ent[1], 'u') &&
          EqualAsciiLower(ent[2], 'o') && EqualAsciiLower(ent[3], 't')) {
        return '"';
      }
      if (EqualAsciiLower(ent[0], 'a') && EqualAsciiLower(ent[1], 'p') &&
          EqualAsciiLower(ent[2], 'o') && EqualAsciiLower(ent[3], 's')) {
        return '\'';
      }
      return '\0';
    default:
      return '\0';
  }
}

std::string MakeCloseError(std::string_view tag) {
  return std::string(tag) + " must be closed with </" + std::string(tag) + ">";
}

std::string MakeQuoteError(std::string_view attr) {
  return "<" + std::string(attr) +
         "> attribute text: couldn't find matching quote";
}

template <typename T, typename Parser>
bool ReadParsed(XmlReader& reader, T& out, Parser parse) {
  std::string_view sv;
  if (!reader.ReadText(sv)) {
    return false;
  }
  out = parse(sv);
  return true;
}

template <typename T>
void AppendInteger(std::string& buf, T value) {
  char tmp[32];
  auto result = std::to_chars(tmp, tmp + sizeof(tmp), value);
  buf.append(tmp, static_cast<size_t>(result.ptr - tmp));
}

}  // namespace

XmlReader::XmlReader(std::string_view data) : data_(data) {
  open_tags_.reserve(16);
}

bool XmlReader::SetError(std::string msg) {
  if (error_.empty()) {
    error_ = std::move(msg);
  }
  state_ = State::Error;
  return false;
}

void XmlReader::SkipAsciiWhitespace() {
  while (pos_ < data_.size() && IsTagSpace(data_[pos_])) {
    ++pos_;
  }
}

bool XmlReader::SkipComment() {
  pos_ += 4;  // skip "<!--"
  size_t end = data_.find("-->", pos_);
  if (end == std::string_view::npos) {
    return SetError("Unterminated comment");
  }
  pos_ = end + 3;
  return true;
}

bool XmlReader::SkipProcessingInstruction() {
  pos_ += 2;  // skip "<?"
  size_t end = data_.find("?>", pos_);
  if (end == std::string_view::npos) {
    return SetError("Unterminated processing instruction");
  }
  pos_ = end + 2;
  return true;
}

bool XmlReader::SkipDeclaration() {
  pos_ += 2;  // skip "<!"
  char quote = '\0';
  int brackets = 0;
  while (pos_ < data_.size()) {
    char c = data_[pos_++];
    if (quote != '\0') {
      if (c == quote) {
        quote = '\0';
      }
    } else if (c == '\'' || c == '"') {
      quote = c;
    } else if (c == '[') {
      ++brackets;
    } else if (c == ']' && brackets > 0) {
      --brackets;
    } else if (c == '>' && brackets == 0) {
      return true;
    }
  }
  return SetError("Unterminated declaration");
}

bool XmlReader::ParseOpenTagName() {
  ++pos_;  // skip '<'
  size_t end = data_.find_first_of(" \t\r\n/>", pos_);
  if (end == std::string_view::npos) {
    return SetError("Element must be closed.");
  }
  if (end == pos_) {
    return SetError("Empty element name.");
  }
  current_name_ = data_.substr(pos_, end - pos_);
  pos_ = end;
  state_ = State::InStartTag;
  return true;
}

XmlReader::MetaResult XmlReader::TrySkipMetaTag() {
  if (data_.substr(pos_, 4) == "<!--") {
    return SkipComment() ? MetaResult::Skipped : MetaResult::Error;
  }
  if (data_.substr(pos_, 2) == "<?") {
    return SkipProcessingInstruction() ? MetaResult::Skipped
                                       : MetaResult::Error;
  }
  if (data_.substr(pos_, 2) == "<!") {
    return SkipDeclaration() ? MetaResult::Skipped : MetaResult::Error;
  }
  return MetaResult::None;
}

bool XmlReader::NextRoot() {
  if (state_ != State::BeforeRoot) {
    return false;
  }
  while (pos_ < data_.size()) {
    size_t lt = data_.find('<', pos_);
    if (lt == std::string_view::npos) {
      state_ = State::Done;
      return false;
    }
    pos_ = lt;
    MetaResult meta = TrySkipMetaTag();
    if (meta == MetaResult::Skipped) {
      continue;
    }
    if (meta == MetaResult::Error) {
      return false;
    }
    if (data_.substr(pos_, 2) == "</") {
      return SetError("Unexpected closing tag.");
    }
    return ParseOpenTagName();
  }
  state_ = State::Done;
  return false;
}

bool XmlReader::ParseNextAttribute(
    std::string_view& name_out, std::string_view& raw_value_out,
    bool& has_more) {
  has_more = false;
  if (state_ != State::InStartTag) {
    return false;
  }

  SkipAsciiWhitespace();
  if (pos_ >= data_.size()) {
    return SetError("Element must be closed.");
  }

  char ch = data_[pos_];
  if (ch == '>' || ch == '/') {
    return true;
  }

  size_t end = data_.find_first_of(" \t\r\n=/>", pos_);
  if (end == std::string_view::npos || end == pos_) {
    return SetError("<" + std::string(current_name_) + "> attribute has error");
  }

  name_out = data_.substr(pos_, end - pos_);
  raw_value_out = {};
  pos_ = end;

  SkipAsciiWhitespace();
  if (pos_ < data_.size() && data_[pos_] == '=') {
    ++pos_;
    SkipAsciiWhitespace();
    if (pos_ >= data_.size()) {
      return SetError(MakeQuoteError(name_out));
    }

    char quote = data_[pos_];
    if (quote == '"' || quote == '\'') {
      ++pos_;
      end = data_.find(quote, pos_);
      if (end == std::string_view::npos) {
        return SetError(MakeQuoteError(name_out));
      }
      raw_value_out = TrimAscii(data_.substr(pos_, end - pos_));
      pos_ = end + 1;
    } else {
      size_t val_end = pos_;
      while (val_end < data_.size()) {
        char vc = data_[val_end];
        if (IsTagSpace(vc) || vc == '>' ||
            (vc == '/' && val_end + 1 < data_.size() &&
             data_[val_end + 1] == '>')) {
          break;
        }
        ++val_end;
      }
      if (val_end == data_.size()) {
        return SetError(MakeQuoteError(name_out));
      }
      raw_value_out = TrimAscii(data_.substr(pos_, val_end - pos_));
      pos_ = val_end;
    }
  }

  has_more = true;
  return true;
}

bool XmlReader::NextAttribute(
    std::string_view& name_out, std::string_view& value_out) {
  std::string_view raw_value;
  bool has_more = false;
  if (!ParseNextAttribute(name_out, raw_value, has_more) || !has_more) {
    return false;
  }
  value_out = Unescape(raw_value, scratch_);
  return true;
}

bool XmlReader::EnterElement() {
  if (state_ != State::InStartTag) {
    return false;
  }

  // Drain any unread attributes while validating syntax.
  std::string_view unused_name;
  std::string_view unused_val;
  bool has_more = false;
  do {
    if (!ParseNextAttribute(unused_name, unused_val, has_more)) {
      return false;
    }
  } while (has_more);

  if (pos_ >= data_.size()) {
    return SetError("Element must be closed.");
  }

  if (data_[pos_] == '/') {
    ++pos_;
    if (pos_ >= data_.size() || data_[pos_] != '>') {
      return SetError("Element must be closed.");
    }
    ++pos_;
    state_ = open_tags_.empty() ? State::Done : State::InElement;
    return false;
  }

  if (data_[pos_] != '>') {
    return SetError("Element must be closed.");
  }

  ++pos_;
  open_tags_.push_back(current_name_);
  state_ = State::InElement;
  return true;
}

bool XmlReader::NextChild() {
  if (state_ == State::InStartTag) {
    if (!SkipElement()) {
      return false;
    }
  }
  if (state_ != State::InElement) {
    return false;
  }

  while (pos_ < data_.size()) {
    size_t lt = data_.find('<', pos_);
    if (lt == std::string_view::npos) {
      return SetError(MakeCloseError(open_tags_.back()));
    }
    pos_ = lt;

    MetaResult meta = TrySkipMetaTag();
    if (meta == MetaResult::Skipped) {
      continue;
    }
    if (meta == MetaResult::Error) {
      return false;
    }
    if (data_.substr(pos_, 2) == "</") {
      pos_ += 2;
      SkipAsciiWhitespace();
      size_t end = data_.find_first_of(" \t\r\n>", pos_);
      if (end == std::string_view::npos || end == pos_) {
        return SetError(MakeCloseError(open_tags_.back()));
      }
      std::string_view close_name = data_.substr(pos_, end - pos_);
      pos_ = end;
      SkipAsciiWhitespace();
      if (pos_ >= data_.size() || data_[pos_] != '>') {
        return SetError(MakeCloseError(open_tags_.back()));
      }
      ++pos_;

      std::string_view expected = open_tags_.back();
      open_tags_.pop_back();
      if (close_name != expected) {
        return SetError(
            "'<" + std::string(expected) + "> ... </" +
            std::string(close_name) + ">' is not well-formed.");
      }
      state_ = open_tags_.empty() ? State::Done : State::InElement;
      current_name_ = {};
      return false;
    }

    return ParseOpenTagName();
  }

  return SetError(MakeCloseError(open_tags_.back()));
}

bool XmlReader::ReadLeadingText(std::string_view& text_out) {
  if (state_ != State::InElement) {
    return false;
  }
  size_t lt = data_.find('<', pos_);
  if (lt == std::string_view::npos) {
    return SetError(MakeCloseError(open_tags_.back()));
  }
  std::string_view raw = TrimAscii(data_.substr(pos_, lt - pos_));
  pos_ = lt;
  text_out = Unescape(raw, scratch_);
  return true;
}

bool XmlReader::ReadText(std::string_view& text_out) {
  if (state_ != State::InStartTag) {
    return false;
  }
  if (!EnterElement()) {
    if (HasError()) {
      return false;
    }
    text_out = {};
    return true;
  }
  if (!ReadLeadingText(text_out)) {
    return false;
  }
  while (NextChild()) {
    if (!SkipElement()) {
      return false;
    }
  }
  return !HasError();
}

bool XmlReader::ReadText(std::string& text_out) {
  std::string_view sv;
  if (!ReadText(sv)) {
    return false;
  }
  text_out.assign(sv.data(), sv.size());
  return true;
}

bool XmlReader::ReadInt(int& out) {
  return ReadParsed(
      *this, out, [](std::string_view sv) { return ParseInt(sv); });
}

bool XmlReader::ReadUnsigned(unsigned& out) {
  return ReadParsed(
      *this, out, [](std::string_view sv) { return ParseUnsigned(sv); });
}

bool XmlReader::ReadFloat(float& out) {
  return ReadParsed(
      *this, out, [](std::string_view sv) { return ParseFloat(sv); });
}

bool XmlReader::ReadBool(bool& out) {
  return ReadParsed(*this, out, ParseBool);
}

bool XmlReader::SkipElement() {
  if (state_ == State::Error) {
    return false;
  }
  if (state_ != State::InStartTag) {
    return true;
  }

  const size_t target_depth = open_tags_.size();
  if (!EnterElement()) {
    return !HasError();
  }
  while (open_tags_.size() > target_depth) {
    if (NextChild()) {
      if (!EnterElement() && HasError()) {
        return false;
      }
    } else if (HasError()) {
      return false;
    }
  }
  return true;
}

std::string_view XmlReader::Unescape(
    std::string_view raw, std::string& scratch) {
  size_t amp = raw.find('&');
  if (amp == std::string_view::npos) {
    return raw;
  }

  bool modified = false;
  size_t copied = 0;
  size_t pos = amp;
  while (pos < raw.size()) {
    amp = raw.find('&', pos);
    if (amp == std::string_view::npos) {
      break;
    }

    // Known entities have length 2..4, so ';' must appear within 5 bytes.
    const size_t max_semi = std::min(raw.size(), amp + 6);
    size_t semi = std::string_view::npos;
    for (size_t i = amp + 1; i < max_semi; ++i) {
      if (raw[i] == ';') {
        semi = i;
        break;
      }
      if (raw[i] == '&') {
        break;
      }
    }

    char decoded = '\0';
    if (semi != std::string_view::npos) {
      decoded = MatchEntity(raw.substr(amp + 1, semi - amp - 1));
    }

    if (decoded != '\0') {
      if (!modified) {
        scratch.clear();
        scratch.reserve(raw.size());
        modified = true;
      }
      scratch.append(raw.data() + copied, amp - copied);
      scratch.push_back(decoded);
      copied = semi + 1;
      pos = copied;
    } else {
      pos = amp + 1;
    }
  }

  if (!modified) {
    return raw;
  }
  scratch.append(raw.data() + copied, raw.size() - copied);
  return scratch;
}

int XmlReader::ParseInt(std::string_view s, int fallback) {
  s = TrimAscii(s);
  if (s.size() >= 2 && s[0] == '+' && s[1] >= '0' && s[1] <= '9') {
    s.remove_prefix(1);
  }
  int value = fallback;
  auto result = std::from_chars(s.data(), s.data() + s.size(), value);
  if (result.ec != std::errc() || result.ptr == s.data()) {
    return fallback;
  }
  return value;
}

unsigned XmlReader::ParseUnsigned(std::string_view s, unsigned fallback) {
  s = TrimAscii(s);
  if (s.size() >= 2 && s[0] == '+' && s[1] >= '0' && s[1] <= '9') {
    s.remove_prefix(1);
  }
  int base = 10;
  if (s.size() >= 3 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
    s.remove_prefix(2);
    base = 16;
  }
  unsigned value = fallback;
  auto result = std::from_chars(s.data(), s.data() + s.size(), value, base);
  if (result.ec != std::errc() || result.ptr == s.data()) {
    return fallback;
  }
  return value;
}

float XmlReader::ParseFloat(std::string_view s, float fallback) {
  s = TrimAscii(s);
  if (s.empty()) {
    return fallback;
  }
  char stack_buf[64];
  std::string heap_buf;
  const char* cstr = nullptr;
  if (s.size() < sizeof(stack_buf)) {
    std::memcpy(stack_buf, s.data(), s.size());
    stack_buf[s.size()] = '\0';
    cstr = stack_buf;
  } else {
    heap_buf.assign(s.data(), s.size());
    cstr = heap_buf.c_str();
  }
  char* end_ptr = nullptr;
  float out = std::strtof(cstr, &end_ptr);
  if (end_ptr == cstr || !std::isfinite(out)) {
    return fallback;
  }
  return out;
}

bool XmlReader::ParseBool(std::string_view s) { return ParseInt(s, 0) != 0; }

// --- XmlWriter ---

XmlWriter::XmlWriter(bool write_tabs) : write_tabs_(write_tabs) {
  stack_.reserve(16);
}

XmlWriter::XmlWriter(RageFileBasic& file, bool write_tabs)
    : file_(&file), write_tabs_(write_tabs) {
  stack_.reserve(16);
}

void XmlWriter::WriteHeader(std::string_view stylesheet) {
  buf_.append("<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\r\n");
  if (!stylesheet.empty()) {
    buf_.append("<?xml-stylesheet type=\"text/xsl\" href=\"");
    buf_.append(stylesheet.data(), stylesheet.size());
    buf_.append("\"?>\r\n");
  }
  MaybeFlush();
}

void XmlWriter::WriteNewline() {
  buf_.append("\r\n");
  MaybeFlush();
}

void XmlWriter::CloseParentStartTag() {
  if (!stack_.empty()) {
    OpenElement& parent = stack_.back();
    if (parent.start_tag_open) {
      buf_.push_back('>');
      parent.start_tag_open = false;
    }
    parent.has_children = true;
  }
}

void XmlWriter::AppendIndent(size_t depth) {
  buf_.append("\r\n");
  if (write_tabs_ && depth > 0) {
    buf_.append(depth, '\t');
  }
}

void XmlWriter::AppendValue(std::string_view value) {
  size_t start = 0;
  for (size_t i = 0; i < value.size(); ++i) {
    const char* repl = nullptr;
    switch (value[i]) {
      case '&':
        repl = "&amp;";
        break;
      case '"':
        repl = "&quot;";
        break;
      case '\'':
        repl = "&apos;";
        break;
      case '<':
        repl = "&lt;";
        break;
      case '>':
        repl = "&gt;";
        break;
      default:
        continue;
    }
    if (i > start) {
      buf_.append(value.data() + start, i - start);
    }
    buf_.append(repl);
    start = i + 1;
  }
  if (start < value.size()) {
    buf_.append(value.data() + start, value.size() - start);
  }
}

void XmlWriter::AppendValue(const char* value) {
  AppendValue(std::string_view(value != nullptr ? value : ""));
}

void XmlWriter::AppendValue(int value) { AppendInteger(buf_, value); }

void XmlWriter::AppendValue(unsigned value) { AppendInteger(buf_, value); }

void XmlWriter::AppendValue(float value) {
  char tmp[64];
  int len = std::snprintf(tmp, sizeof(tmp), "%f", static_cast<double>(value));
  if (len > 0) {
    buf_.append(tmp, std::min(static_cast<size_t>(len), sizeof(tmp) - 1));
  }
}

void XmlWriter::AppendValue(bool value) { buf_.push_back(value ? '1' : '0'); }

void XmlWriter::BeginElement(std::string_view name) {
  CloseParentStartTag();
  AppendIndent(stack_.size());
  buf_.push_back('<');
  buf_.append(name.data(), name.size());
  stack_.push_back({std::string(name), true, false});
  MaybeFlush();
}

void XmlWriter::EndElement() {
  DEBUG_ASSERT(!stack_.empty());
  OpenElement cur = std::move(stack_.back());
  stack_.pop_back();

  if (cur.start_tag_open) {
    buf_.append("/>");
  } else {
    if (cur.has_children) {
      AppendIndent(stack_.size());
    }
    buf_.append("</");
    buf_.append(cur.name);
    buf_.push_back('>');
  }
  MaybeFlush();
}

void XmlWriter::PrepareText() {
  DEBUG_ASSERT(!stack_.empty());
  OpenElement& cur = stack_.back();
  if (cur.start_tag_open) {
    buf_.push_back('>');
    cur.start_tag_open = false;
  }
  if (cur.has_children) {
    AppendIndent(stack_.size());
  }
}

void XmlWriter::MaybeFlush() {
  if (file_ == nullptr) {
    return;
  }
  if (!ok_) {
    buf_.clear();
    return;
  }
  if (buf_.size() >= kFlushThreshold) {
    FlushBuffer();
  }
}

void XmlWriter::FlushBuffer() {
  if (file_ == nullptr || !ok_ || buf_.empty()) {
    return;
  }
  if (file_->Write(buf_.data(), buf_.size()) == -1) {
    ok_ = false;
  }
  buf_.clear();
}

bool XmlWriter::Flush() {
  FlushBuffer();
  if (file_ != nullptr && ok_) {
    if (file_->Flush() == -1) {
      ok_ = false;
    }
  }
  return ok_;
}

std::string XmlWriter::TakeString() { return std::move(buf_); }
