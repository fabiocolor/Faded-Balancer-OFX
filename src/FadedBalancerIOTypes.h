// Faded Balancer Pro — small I/O types shared with the GPU backends.
// Kept apart from FadedBalancerDPX.h because CUDA sources cannot include the
// OpenEXR headers: under nvcc, Imath replaces its `half` with CUDA's own type.
#ifndef FADED_BALANCER_IO_TYPES_H
#define FADED_BALANCER_IO_TYPES_H

#include <cstdint>

namespace fbio {

struct QuantStats {
  uint64_t clippedLow = 0;
  uint64_t clippedHigh = 0;
};

inline bool hostIsLittleEndian() {
  const uint16_t x = 1;
  return *reinterpret_cast<const uint8_t *>(&x) == 1;
}

}  // namespace fbio

#endif  // FADED_BALANCER_IO_TYPES_H
