// Eval client: sends bit-packed positions to the Python eval server
// (az/eval_server.py) over TCP and receives the policy logits of the legal
// moves and the WDL logits (fp16 on the wire). Follows daishogi's
// src/az/eval_client.h, with only its "legal" request form and a hello
// that checks the rule options.
//
// Wire format (little-endian):
//   hello   : u32 'TJAZ' | u8 jump_capture_any | u8 tetrarch_freeze_on |
//             u16 kNumPlanes
//   reply   : u32 status (0 = ok; 1 = the server's network was trained
//             under other rule options, or other planes; the server then
//             closes the connection)
//   request : u32 n | n * kPackedBytes planes | n fp16 progress |
//             n u16 index counts | u32 canonical policy indices, row-major
//   response: u32 n | fp16 logits of the requested indices, in order |
//             n * 3 fp16 WDL logits

#pragma once

#include <cstdint>
#include <string>

#include "mcts.h"

namespace az {

class PipeEval : public Evaluator {
 public:
  explicit PipeEval(uint16_t port);
  ~PipeEval() override;
  void evaluate(int n, const float* planes, const std::vector<std::vector<int>>& indices,
                std::vector<std::vector<float>>& logits, float* wdl) override;

 private:
  int fd_ = -1;
  std::vector<uint8_t> buf_;
};

uint16_t fp16FromFloat(float f);
float fp16ToFloat(uint16_t h);

}  // namespace az
