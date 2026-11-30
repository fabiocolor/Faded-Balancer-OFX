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
#define FB_ATAN2 atan2f
#define FB_COS cosf
#define FB_SIN sinf
#define FB_FLOOR floorf
#define FB_MATCH_CODE(...) __VA_ARGS__
#include "FadedBalancerMatch.inc"
#undef FB_MATCH_CODE
#undef FB_EXP
#undef FB_LOG
#undef FB_SQRT
#undef FB_ATAN2
#undef FB_COS
#undef FB_SIN
#undef FB_FLOOR
#undef FB_ADDRESS
#undef FB_INLINE
