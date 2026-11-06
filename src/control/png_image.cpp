#include "control/png_image.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

namespace bl2::control {
namespace {

constexpr std::uint32_t kCrcPolynomial = 0xedb88320;
constexpr std::uint32_t kAdlerModulus = 65521;
constexpr std::size_t kStoredBlockBytes = 65535;
constexpr std::size_t kBgraBytes = 4;
constexpr std::size_t kRgbBytes = 3;

std::uint32_t crc32(std::string_view bytes) {
  std::uint32_t crc = 0xffffffff;
  for (const char byte : bytes) {
    crc ^= static_cast<std::uint8_t>(byte);
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc & 1) != 0 ? (crc >> 1) ^ kCrcPolynomial : crc >> 1;
    }
  }
  return ~crc;
}

std::uint32_t adler32(std::string_view bytes) {
  std::uint32_t low = 1;
  std::uint32_t high = 0;
  for (const char byte : bytes) {
    low = (low + static_cast<std::uint8_t>(byte)) % kAdlerModulus;
    high = (high + low) % kAdlerModulus;
  }
  return (high << 16) | low;
}

void put_big_endian(std::string &out, std::uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8) {
    out.push_back(static_cast<char>((value >> shift) & 0xff));
  }
}

using ChunkType = std::array<char, 4>;

void put_chunk(std::string &out, ChunkType type, std::string_view data) {
  put_big_endian(out, static_cast<std::uint32_t>(data.size()));
  std::string body(type.data(), type.size());
  body += data;
  out += body;
  put_big_endian(out, crc32(body));
}

// Each row behind PNG's "no filter" byte, its pixels as RGB.
std::string scanlines(std::span<const std::uint8_t> bgra, std::uint32_t width, std::uint32_t height) {
  std::string lines;
  lines.reserve(std::size_t{height} * (1 + std::size_t{width} * kRgbBytes));
  for (std::size_t row = 0; row < height; ++row) {
    lines.push_back(0);
    for (std::size_t column = 0; column < width; ++column) {
      const std::size_t pixel = (row * width + column) * kBgraBytes;
      lines.push_back(static_cast<char>(bgra[pixel + 2]));
      lines.push_back(static_cast<char>(bgra[pixel + 1]));
      lines.push_back(static_cast<char>(bgra[pixel]));
    }
  }
  return lines;
}

std::string zlib_stored(std::string_view data) {
  std::string out("\x78\x01", 2);
  std::size_t offset = 0;
  do {
    const std::size_t size = std::min(kStoredBlockBytes, data.size() - offset);
    const bool last = offset + size == data.size();
    out.push_back(last ? 1 : 0);
    out.push_back(static_cast<char>(size & 0xff));
    out.push_back(static_cast<char>(size >> 8));
    out.push_back(static_cast<char>(~size & 0xff));
    out.push_back(static_cast<char>((~size >> 8) & 0xff));
    out += data.substr(offset, size);
    offset += size;
  } while (offset < data.size());
  put_big_endian(out, adler32(data));
  return out;
}

} // namespace

std::string png_from_bgra(std::span<const std::uint8_t> bgra, std::uint32_t width, std::uint32_t height) {
  std::string out("\x89PNG\r\n\x1a\n", 8);
  std::string header;
  put_big_endian(header, width);
  put_big_endian(header, height);
  constexpr std::array<char, 5> kEightBitRgb{8, 2, 0, 0, 0};
  header.append(kEightBitRgb.data(), kEightBitRgb.size());
  put_chunk(out, {'I', 'H', 'D', 'R'}, header);
  put_chunk(out, {'I', 'D', 'A', 'T'}, zlib_stored(scanlines(bgra, width, height)));
  put_chunk(out, {'I', 'E', 'N', 'D'}, {});
  return out;
}

} // namespace bl2::control
