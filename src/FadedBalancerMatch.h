#pragma once
#include <math.h>

#ifdef __CUDACC__
#define FB_INLINE __host__ __device__ inline
#else
#define FB_INLINE inline
#endif
#define FB_ADDRESS
#define FB_EXP expf
#define FB_LOG logf
#define FB_SQRT sqrtf
#define FB_MATCH_CODE(...) __VA_ARGS__
#include "FadedBalancerMatch.inc"
#undef FB_MATCH_CODE
#undef FB_EXP
#undef FB_LOG
#undef FB_SQRT
#undef FB_ADDRESS
#undef FB_INLINE
