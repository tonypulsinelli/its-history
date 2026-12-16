#pragma once
// Binary archives for save files. One `io()` function per type serves both
// directions, so the writer and the reader can never drift apart.
//
// Format: little-endian fixed-width integers, doubles as their exact IEEE-754
// bits (a loaded game must continue bit for bit), strings and vectors as a
// u32 count followed by the items. The reader is bounds-checked: a short or
// corrupt file sets `error` and every later read returns zero, so loading
// fails cleanly instead of crashing. Entity references are checked against the
// counts in the header.
#include "ItsHistory/Types.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace ih {
namespace save {

enum class Ref : uint8_t { Person, Household, Building, Record, Fact, Soul, Count };

class Out {
public:
  static constexpr bool kReading = false;
  std::string bytes;

  void u8(uint8_t& v) { bytes.push_back(char(v)); }
  void u32(uint32_t& v) { putLE(v, 4); }
  void i32(int32_t& v) { uint32_t u = uint32_t(v); putLE(u, 4); }
  void u64(uint64_t& v) { putLE(v, 8); }
  void f64(double& v) {
    uint64_t u;
    std::memcpy(&u, &v, 8);
    putLE(u, 8);
  }
  void b(bool& v) { uint8_t x = v ? 1 : 0; u8(x); }
  void str(std::string& s) {
    uint32_t n = uint32_t(s.size());
    u32(n);
    bytes.append(s);
  }
  template <class E> void e(E& v, E) { uint8_t x = uint8_t(v); u8(x); }
  void ref(int32_t& v, Ref, bool = true) { i32(v); }
  void day(int32_t& v) { i32(v); }
  // A count for a vector the caller then fills or walks item by item.
  bool count(size_t& n, size_t) {
    uint32_t c = uint32_t(n);
    u32(c);
    return true;
  }
  bool ok() const { return true; }
  void fail(const char*) {}
  int32_t limits[int(Ref::Count)] = {0, 0, 0, 0, 0, 0};

private:
  void putLE(uint64_t v, int n) {
    for (int i = 0; i < n; ++i) bytes.push_back(char((v >> (8 * i)) & 0xFF));
  }
};

class In {
public:
  static constexpr bool kReading = true;
  In(const std::string& data, size_t pos = 0) : d_(data), pos_(pos) {}
  std::string error;
  int32_t limits[int(Ref::Count)] = {0, 0, 0, 0, 0, 0};

  void u8(uint8_t& v) { v = uint8_t(getLE(1)); }
  void u32(uint32_t& v) { v = uint32_t(getLE(4)); }
  void i32(int32_t& v) { v = int32_t(uint32_t(getLE(4))); }
  void u64(uint64_t& v) { v = getLE(8); }
  void f64(double& v) {
    const uint64_t u = getLE(8);
    std::memcpy(&v, &u, 8);
  }
  void b(bool& v) {
    uint8_t x = 0;
    u8(x);
    if (x > 1) fail("bad bool");
    v = x == 1;
  }
  void str(std::string& s) {
    uint32_t n = 0;
    u32(n);
    if (!need(n)) {
      s.clear();
      return;
    }
    s.assign(d_, pos_, n);
    pos_ += n;
  }
  // Enums: anything past `last` is corruption, not a value.
  template <class E> void e(E& v, E last) {
    uint8_t x = 0;
    u8(x);
    if (x > uint8_t(last)) {
      fail("bad enum value");
      x = 0;
    }
    v = E(x);
  }
  // `allowNone`: false inside id lists (members, children, living), where an
  // empty slot is corruption.
  void ref(int32_t& v, Ref kind, bool allowNone = true) {
    i32(v);
    if ((v == kNone && !allowNone) || (v != kNone && (v < 0 || v >= limits[int(kind)]))) {
      fail("reference out of range");
      v = allowNone ? kNone : 0;
    }
  }
  // Days: kNone or within a sane span of the founding, so date arithmetic in
  // the sim can't overflow on a corrupt file.
  void day(int32_t& v) {
    i32(v);
    if (v != kNone && (v < -kDaySpan || v > kDaySpan)) {
      fail("day out of range");
      v = 0;
    }
  }
  static constexpr int32_t kDaySpan = 1 << 24; // about 46,000 years
  // Reads a count; refuses counts the remaining bytes can't possibly hold
  // (each item takes at least `minItemBytes`), so a corrupt count can't make
  // us allocate gigabytes.
  bool count(size_t& n, size_t minItemBytes) {
    uint32_t c = 0;
    u32(c);
    if (!error.empty()) return false;
    if (minItemBytes > 0 && uint64_t(c) * minItemBytes > uint64_t(d_.size() - pos_)) {
      fail("count larger than the file");
      n = 0;
      return false;
    }
    n = c;
    return true;
  }
  bool ok() const { return error.empty(); }
  bool atEnd() const { return pos_ == d_.size(); }
  void fail(const char* why) {
    if (error.empty()) error = std::string(why) + " at byte " + std::to_string(pos_);
  }

private:
  bool need(size_t n) {
    if (!error.empty()) return false;
    if (d_.size() - pos_ < n) {
      fail("file ends early");
      return false;
    }
    return true;
  }
  uint64_t getLE(int n) {
    if (!need(size_t(n))) return 0;
    uint64_t v = 0;
    for (int i = 0; i < n; ++i) v |= uint64_t(uint8_t(d_[pos_ + size_t(i)])) << (8 * i);
    pos_ += size_t(n);
    return v;
  }
  const std::string& d_;
  size_t pos_;
};

// Vectors: count, then each item through `fn(archive, item)`.
template <class A, class T, class F> void vec(A& a, std::vector<T>& v, size_t minItemBytes, F fn) {
  size_t n = v.size();
  if (!a.count(n, minItemBytes)) return;
  if (A::kReading) v.assign(n, T());
  for (size_t i = 0; i < n && a.ok(); ++i) fn(a, v[i]);
}

template <class A> void strings(A& a, std::vector<std::string>& v) {
  vec(a, v, 4, [](A& ar, std::string& s) { ar.str(s); });
}

template <class A> void refs(A& a, std::vector<int32_t>& v, Ref kind) {
  vec(a, v, 4, [kind](A& ar, int32_t& x) { ar.ref(x, kind, false); });
}

} // namespace save
} // namespace ih

namespace ih {
struct SimConfig;
namespace save {
// The whole config, through visitConfig (ConfigIO.cpp), exact to the bit.
void config(Out& a, SimConfig& c);
void config(In& a, SimConfig& c);
} // namespace save
} // namespace ih
