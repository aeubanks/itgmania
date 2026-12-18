#ifndef STDSTRING_H
#define STDSTRING_H

#include <cctype>
#include <cstdarg>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>

/* In RageUtil: */
void MakeUpper(char* p, size_t len);
void MakeUpper(wchar_t* p, size_t len);

// FIXME: separate these into functions that either modify the argument, or
// return a new string leaving the original unmodified.
inline std::string MakeLower(std::string&& s) {
  for (size_t i = 0; i < s.size(); ++i) {
    s[i] = tolower(s[i]);
  }
  return std::move(s);
}
inline std::string& MakeLower(std::string& s) {
  for (size_t i = 0; i < s.size(); ++i) {
    s[i] = tolower(s[i]);
  }
  return s;
}
inline std::string MakeUpper(std::string&& s) {
  for (size_t i = 0; i < s.size(); ++i) {
    s[i] = toupper(s[i]);
  }
  return std::move(s);
}
inline std::string& MakeUpper(std::string& s) {
  for (size_t i = 0; i < s.size(); ++i) {
    s[i] = toupper(s[i]);
  }
  return s;
}
inline char sstolower(char ch) noexcept {
  return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch + 'a' - 'A') : ch;
}
inline bool EqualsNoCase(std::string_view s1, std::string_view s2) noexcept {
  if (s1.size() != s2.size()) {
    return false;
  }
  for (size_t i = 0; i < s1.size(); ++i) {
    if (sstolower(s1[i]) != sstolower(s2[i])) {
      return false;
    }
  }
  return true;
}
inline int CompareNoCase(std::string_view s1, std::string_view s2) noexcept {
  const size_t len = s1.length();
  const size_t other_len = s2.length();
  const size_t end = len < other_len ? len : other_len;
  for (size_t i = 0; i < end; ++i) {
    const int a = static_cast<unsigned char>(sstolower(s1[i]));
    const int b = static_cast<unsigned char>(sstolower(s2[i]));
    if (a != b) {
      return a - b;
    }
  }
  if (len != other_len) {
    return len < other_len ? -1 : 1;
  }
  return 0;
}

inline int ssicmp(const char* pA1, const char* pA2) {
  unsigned char f;
  unsigned char l;
  do {
    f = static_cast<unsigned char>(sstolower(*(pA1++)));
    l = static_cast<unsigned char>(sstolower(*(pA2++)));
  } while ((f) && (f == l));
  return static_cast<int>(f) - static_cast<int>(l);
}
struct StdStringLessNoCase {
  using is_transparent = void;
  bool operator()(
      std::string_view sLeft, std::string_view sRight) const noexcept {
    return CompareNoCase(sLeft, sRight) < 0;
  }
};
struct StdStringEqualNoCase {
  bool operator()(
      std::string_view sLeft, std::string_view sRight) const noexcept {
    return EqualsNoCase(sLeft, sRight);
  }
};
struct StdStringHashNoCase {
  size_t operator()(std::string_view s) const noexcept {
    // FNV-1a
    if constexpr (sizeof(size_t) == 8) {
      size_t h = 14695981039346656037ULL;
      for (char c : s) {
        h ^= static_cast<unsigned char>(sstolower(c));
        h *= 1099511628211ULL;
      }
      return h;
    } else {
      size_t h = 2166136261U;
      for (char c : s) {
        h ^= static_cast<unsigned char>(sstolower(c));
        h *= 16777619U;
      }
      return h;
    }
  }
};

inline std::string Left(const std::string& s, int n) {
  if (n < 0) {
    n = 0;
  }
  if (n > static_cast<int>(s.size())) {
    n = static_cast<int>(s.size());
  }
  return s.substr(0, n);
}
inline std::string Right(const std::string& s, int n) {
  if (n < 0) {
    n = 0;
  }
  if (n > static_cast<int>(s.size())) {
    n = static_cast<int>(s.size());
  }
  return s.substr(static_cast<int>(s.size()) - n);
}
inline void Replace(
    std::string& s, const std::string& a, const std::string& b) {
  size_t idx = 0;
  size_t a_len = a.length();
  size_t b_len = b.length();
  while (idx = s.find(a, idx), idx != std::string::npos) {
    s.replace(idx, a_len, b);
    idx += b_len;
  }
}
inline void Replace(std::string& s, char a, char b) {
  size_t len = s.length();
  for (size_t i = 0; i < len; ++i) {
    if (s[i] == a) {
      s[i] = b;
    }
  }
}

#endif  // #ifndef STDSTRING_H
