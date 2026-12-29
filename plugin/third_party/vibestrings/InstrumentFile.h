// Reads the instruments that VibeStrings exports for its plug-in (*.vsinst).
//
// The file holds named arrays, ready to be used where they lie: loading it is reading it and checking it, nothing is parsed or
// computed. Header only, C++17, no dependency. docs/PLUGIN_FILE.md describes the layout and the meaning of each name;
// python/vibestrings/plugin/container.py writes the same layout.
//
// Load on a thread that may wait (never the audio thread), then give the finished object to the audio thread. After loading,
// everything is const and can be read by several threads and several instances at once. Looking for a name compares strings: take
// the arrays once, when the instrument is prepared.
//
//     vibestrings::InstrumentFile file;
//     if (!file.load(path)) show(file.error());
//     auto loss = file.numbers("strings/set/loss");          // [set, string, coefficient]
//     double x = loss(set, string, k);

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace vibestrings {

static_assert(sizeof(double) == 8 && std::numeric_limits<double>::is_iec559, "the file holds IEEE doubles");

/// An array of the file, in C order: the last index moves fastest. Valid as long as its InstrumentFile lives.
template <class T>
class ArrayView {
public:
  ArrayView() = default;
  ArrayView(const T* data, std::array<std::size_t, 4> shape, std::size_t dimensions) : data_(data), shape_(shape), dimensions_(dimensions) {}

  explicit operator bool() const { return data_ != nullptr; }        // false: no such name, or another type
  const T* data() const { return data_; }
  const T* begin() const { return data_; }
  const T* end() const { return data_ + size(); }
  std::size_t dimensions() const { return dimensions_; }
  std::size_t shape(std::size_t axis) const { return axis < dimensions_ ? shape_[axis] : 1; }
  std::size_t size() const { return data_ ? shape(0) * shape(1) * shape(2) * shape(3) : 0; }
  const T& operator[](std::size_t i) const { return data_[i]; }

  /// Element at as many indices as there are dimensions. Not checked.
  template <class... I>
  const T& operator()(I... index) const {
    std::size_t at = 0, axis = 0;
    ((at = at * shape_[axis++] + static_cast<std::size_t>(index)), ...);
    return data_[at];
  }

  /// First element of a row: row(i) is &a(i, 0, ...), row(i, j) is &a(i, j, 0, ...).
  template <class... I>
  const T* row(I... index) const {
    std::size_t at = 0, axis = 0;
    ((at = at * shape_[axis++] + static_cast<std::size_t>(index)), ...);
    for (; axis < dimensions_; ++axis) at *= shape_[axis];
    return data_ + at;
  }

private:
  const T* data_ = nullptr;
  std::array<std::size_t, 4> shape_{};
  std::size_t dimensions_ = 0;
};

class InstrumentFile {
public:
  static constexpr std::uint32_t kVersion = 1;
  enum Type : std::uint32_t { kNumbers = 1, kIntegers = 2, kText = 3 };

  /// One line of the table, as it is in the file.
  struct Entry {
    char name[64];
    std::uint32_t type, dimensions;
    std::uint64_t shape[4];
    std::uint64_t offset, bytes;
    std::uint64_t reserved;
  };
  static_assert(sizeof(Entry) == 128, "the table of the file has lines of 128 bytes");

  /// False if the file cannot be used; error() then says why, and nothing is held.
  bool load(const std::filesystem::path& path) {
    clear();
    std::error_code problem;
    const auto size = std::filesystem::file_size(path, problem);
    if (problem) return fail("the file cannot be opened");
    if (size < kHeader || size > kLargest) return fail(kForeign);
    if (!allocate(static_cast<std::size_t>(size))) return fail("not enough memory");
    std::ifstream in(path, std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(data_.get()), static_cast<std::streamsize>(size_))) return fail("the file cannot be read");
    return check();
  }

  /// The same from bytes that are copied, such as the state saved by a host.
  bool loadFromMemory(const void* bytes, std::size_t size) {
    clear();
    if (!bytes || size < kHeader || size > kLargest) return fail(kForeign);
    if (!allocate(size)) return fail("not enough memory");
    std::memcpy(data_.get(), bytes, size);
    return check();
  }

  void clear() {
    data_.reset();
    size_ = count_ = 0;
    error_.clear();
  }

  bool loaded() const { return data_ != nullptr; }
  const std::string& error() const { return error_; }
  const void* bytes() const { return data_.get(); }                  // the whole file, to keep it in the state of the host
  std::size_t size() const { return size_; }
  std::size_t entries() const { return count_; }
  const Entry& entry(std::size_t i) const { return table()[i]; }

  ArrayView<double> numbers(std::string_view name) const { return view<double>(name, kNumbers); }
  ArrayView<std::int64_t> integers(std::string_view name) const { return view<std::int64_t>(name, kIntegers); }

  /// Empty if there is no such text. Lists hold one item per line.
  std::string_view text(std::string_view name) const {
    const Entry* e = find(name);
    return e && e->type == kText ? std::string_view(reinterpret_cast<const char*>(data_.get()) + e->offset, static_cast<std::size_t>(e->bytes))
                                 : std::string_view();
  }

  bool has(std::string_view name) const { return find(name) != nullptr; }

  /// A single value, whole or not; `missing` if there is none of that name.
  double number(std::string_view name, double missing = 0.0) const {
    if (const auto x = numbers(name); x.size() == 1) return x[0];
    if (const auto x = integers(name); x.size() == 1) return static_cast<double>(x[0]);
    return missing;
  }

private:
  static constexpr std::size_t kHeader = 64, kAlign = 64;
  static constexpr std::uint64_t kLargest = std::uint64_t(1) << 30;
  static constexpr const char* kForeign = "this is not an instrument exported by VibeStrings";
  static constexpr const char* kDamaged = "this file is damaged or incomplete";

  struct Free {
    void operator()(unsigned char* p) const { ::operator delete[](p, std::align_val_t(kAlign)); }
  };

  bool fail(const char* why) {
    clear();
    error_ = why;
    return false;
  }

  bool allocate(std::size_t size) {
    data_.reset(static_cast<unsigned char*>(::operator new[](size, std::align_val_t(kAlign), std::nothrow)));
    size_ = data_ ? size : 0;
    return loaded();
  }

  const Entry* table() const { return reinterpret_cast<const Entry*>(data_.get() + kHeader); }

  static std::string_view nameOf(const Entry& e) { return {e.name, ::strnlen(e.name, sizeof e.name)}; }

  template <class T>
  T at(std::size_t offset) const {
    T x;
    std::memcpy(&x, data_.get() + offset, sizeof x);
    return x;
  }

  /// Everything that the getters rely on is checked here, once.
  bool check() {
    if (std::memcmp(data_.get(), "VibeStr\x1a", 8) != 0) return fail(kForeign);
    const auto version = at<std::uint32_t>(8);
    if (version != kVersion) return fail("this file comes from another version of VibeStrings: export the instrument again");
    const auto count = at<std::uint32_t>(12);
    if (at<std::uint64_t>(16) != size_ || count > (size_ - kHeader) / sizeof(Entry)) return fail(kDamaged);
    if (at<std::uint32_t>(24) != crc32(data_.get() + kHeader, size_ - kHeader)) return fail(kDamaged);
    for (std::size_t i = 0; i < count; ++i) {
      const Entry& e = table()[i];
      if (e.type < kNumbers || e.type > kText || e.dimensions > 4 || e.offset > size_ || e.bytes > size_ - e.offset || e.offset % kAlign)
        return fail(kDamaged);
      std::uint64_t bytes = e.type == kText ? 1 : 8;
      for (std::uint32_t d = 0; d < e.dimensions; ++d) {
        if (e.shape[d] > kLargest || (e.shape[d] && bytes > kLargest / e.shape[d])) return fail(kDamaged);
        bytes *= e.shape[d];
      }
      if (bytes != e.bytes || nameOf(e).size() == sizeof e.name || (i && !(nameOf(table()[i - 1]) < nameOf(e)))) return fail(kDamaged);
    }
    count_ = count;
    return true;
  }

  const Entry* find(std::string_view name) const {
    std::size_t low = 0, high = count_;
    while (low < high) {
      const std::size_t middle = (low + high) / 2;
      const int order = nameOf(table()[middle]).compare(name);
      if (order == 0) return &table()[middle];
      (order < 0 ? low : high) = order < 0 ? middle + 1 : middle;
    }
    return nullptr;
  }

  template <class T>
  ArrayView<T> view(std::string_view name, Type type) const {
    const Entry* e = find(name);
    if (!e || e->type != type) return {};
    std::array<std::size_t, 4> shape{};
    for (std::size_t d = 0; d < e->dimensions; ++d) shape[d] = static_cast<std::size_t>(e->shape[d]);
    return {reinterpret_cast<const T*>(data_.get() + e->offset), shape, e->dimensions};
  }

  /// CRC-32 of zlib, eight bytes at a time.
  static std::uint32_t crc32(const unsigned char* p, std::size_t n) {
    static const auto tables = [] {
      std::array<std::array<std::uint32_t, 256>, 8> t{};
      for (std::uint32_t i = 0; i < 256; ++i) {
        std::uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (c & 1 ? 0xEDB88320u : 0u);
        t[0][i] = c;
      }
      for (std::uint32_t i = 0; i < 256; ++i)
        for (std::size_t k = 1; k < 8; ++k) t[k][i] = (t[k - 1][i] >> 8) ^ t[0][t[k - 1][i] & 255];
      return t;
    }();
    std::uint32_t c = 0xFFFFFFFFu;
    for (; n >= 8; p += 8, n -= 8) {
      std::uint32_t a, b;
      std::memcpy(&a, p, 4);
      std::memcpy(&b, p + 4, 4);
      a ^= c;
      c = tables[7][a & 255] ^ tables[6][(a >> 8) & 255] ^ tables[5][(a >> 16) & 255] ^ tables[4][a >> 24] ^
          tables[3][b & 255] ^ tables[2][(b >> 8) & 255] ^ tables[1][(b >> 16) & 255] ^ tables[0][b >> 24];
    }
    for (; n; ++p, --n) c = (c >> 8) ^ tables[0][(c ^ *p) & 255];
    return ~c;
  }

  std::unique_ptr<unsigned char[], Free> data_;
  std::size_t size_ = 0, count_ = 0;
  std::string error_;
};

}  // namespace vibestrings
