// Follows daishogi src/az/eval_client.cpp; see eval_client.h.

#include "eval_client.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstring>
#include <stdexcept>

#include "encode.h"

namespace az {

uint16_t fp16FromFloat(float f) {
  uint32_t x;
  std::memcpy(&x, &f, 4);
  const uint32_t sign = (x >> 16) & 0x8000;
  const int exp = static_cast<int>((x >> 23) & 0xff) - 112;
  const uint32_t mant = x & 0x7fffff;
  if (exp <= 0) return static_cast<uint16_t>(sign);
  if (exp >= 31) return static_cast<uint16_t>(sign | 0x7bff);
  return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exp) << 10) | (mant >> 13));
}

float fp16ToFloat(uint16_t h) {
  const uint32_t sign = static_cast<uint32_t>(h & 0x8000) << 16;
  int exp = (h >> 10) & 0x1f;
  uint32_t mant = h & 0x3ff;
  uint32_t f;
  if (exp == 0) {
    if (!mant) {
      f = sign;
    } else {
      exp = 1;
      while (!(mant & 0x400)) {
        mant <<= 1;
        --exp;
      }
      mant &= 0x3ff;
      f = sign | (static_cast<uint32_t>(exp + 127 - 15) << 23) | (mant << 13);
    }
  } else if (exp == 31) {
    f = sign | 0x7f800000 | (mant << 13);
  } else {
    f = sign | (static_cast<uint32_t>(exp + 127 - 15) << 23) | (mant << 13);
  }
  float out;
  std::memcpy(&out, &f, 4);
  return out;
}

namespace {

void writeAll(int fd, const void* data, size_t n) {
  const uint8_t* p = static_cast<const uint8_t*>(data);
  while (n) {
    const ssize_t w = ::write(fd, p, n);
    if (w <= 0) throw std::runtime_error("eval socket write failed");
    p += w;
    n -= static_cast<size_t>(w);
  }
}

void readAll(int fd, void* data, size_t n) {
  uint8_t* p = static_cast<uint8_t*>(data);
  while (n) {
    const ssize_t r = ::read(fd, p, n);
    if (r <= 0) throw std::runtime_error("eval socket read failed");
    p += r;
    n -= static_cast<size_t>(r);
  }
}

}  // namespace

PipeEval::PipeEval(uint16_t port) {
  fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd_ < 0) throw std::runtime_error("socket() failed");
  const int one = 1;
  ::setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (::connect(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0)
    throw std::runtime_error("connect to eval server failed");
  uint8_t hello[8];
  const uint32_t magic = 0x5A414A54;  // "TJAZ"
  std::memcpy(hello, &magic, 4);
  hello[4] = tenjiku::options().jumpCapture == tenjiku::JumpCapture::Any;
  hello[5] = tenjiku::options().tetrarchFreeze;
  const uint16_t planes = kNumPlanes;
  std::memcpy(hello + 6, &planes, 2);
  writeAll(fd_, hello, sizeof(hello));
  uint32_t status = 1;
  readAll(fd_, &status, 4);
  if (status != 0)
    throw std::runtime_error("eval server refused: its network was trained under other rule options (" +
                             tenjiku::optionsSummary() + " requested)");
}

PipeEval::~PipeEval() {
  if (fd_ >= 0) ::close(fd_);
}

void PipeEval::evaluate(int n, const float* planes, const std::vector<std::vector<int>>& indices,
                        std::vector<std::vector<float>>& logits, float* wdl) {
  if (n < 1 || n > 1024 || indices.size() != size_t(n)) throw std::runtime_error("invalid evaluation batch");
  size_t count = 0;
  for (const auto& row : indices) {
    if (row.size() > 65535) throw std::runtime_error("too many policy indices");
    count += row.size();
  }
  const size_t base = 4 + size_t(n) * (kPackedBytes + 2);
  buf_.assign(base + size_t(n) * 2 + count * 4, 0);
  const uint32_t header = static_cast<uint32_t>(n);
  std::memcpy(buf_.data(), &header, 4);
  for (int i = 0; i < n; ++i) {
    const float progress = packPlanes(planes + size_t(i) * kNumPlanes * kBoard, buf_.data() + 4 + size_t(i) * kPackedBytes);
    const uint16_t half = fp16FromFloat(progress);
    std::memcpy(buf_.data() + 4 + size_t(n) * kPackedBytes + size_t(i) * 2, &half, 2);
    const uint16_t len = static_cast<uint16_t>(indices[i].size());
    std::memcpy(buf_.data() + base + size_t(i) * 2, &len, 2);
  }
  size_t off = base + size_t(n) * 2;
  for (const auto& row : indices)
    for (int index : row) {
      if (index < 0 || index >= kPolicySize) throw std::runtime_error("invalid policy index");
      const uint32_t v = static_cast<uint32_t>(index);
      std::memcpy(buf_.data() + off, &v, 4);
      off += 4;
    }
  writeAll(fd_, buf_.data(), buf_.size());
  uint32_t rn;
  readAll(fd_, &rn, 4);
  if (rn != header) throw std::runtime_error("eval response count mismatch");
  buf_.resize((count + size_t(n) * 3) * 2);
  readAll(fd_, buf_.data(), buf_.size());
  off = 0;
  for (int i = 0; i < n; ++i) {
    logits[i].resize(indices[i].size());
    for (size_t j = 0; j < indices[i].size(); ++j) {
      uint16_t v;
      std::memcpy(&v, buf_.data() + off, 2);
      off += 2;
      logits[i][j] = fp16ToFloat(v);
    }
  }
  for (int i = 0; i < n * 3; ++i) {
    uint16_t v;
    std::memcpy(&v, buf_.data() + off, 2);
    off += 2;
    wdl[i] = fp16ToFloat(v);
  }
}

}  // namespace az
