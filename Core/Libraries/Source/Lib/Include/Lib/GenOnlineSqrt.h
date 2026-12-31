/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/


#pragma once

#include <math.h>

#if defined(_M_X64) || defined(__x86_64__) || defined(__SSE2__) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <emmintrin.h>
#define GENONLINE_SQRT_SSE2 (1)
#elif defined(_M_ARM64) || defined(__aarch64__)
#include <arm_neon.h>
#define GENONLINE_SQRT_NEON (1)
#elif defined(_M_IX86) || defined(__i386__)
#include <gmath.h>
#endif

// IEEE 754 requires a correctly rounded square root, so these give the same bits as gm_sqrtf and gm_sqrt on every conforming CPU.
inline float GenOnlineSqrtf(float x)
{
#if GENONLINE_SQRT_SSE2
	return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x)));
#elif GENONLINE_SQRT_NEON
	// The intrinsic compiles to fsqrt without the C library call that sqrtf keeps for negative input to set errno.
	return vget_lane_f32(vsqrt_f32(vdup_n_f32(x)), 0);
#elif defined(_M_IX86) || defined(__i386__)
	// x87 code can round twice through extended precision, so it keeps the software square root.
	return gm_sqrtf(x);
#else
	return sqrtf(x);
#endif
}

inline double GenOnlineSqrt(double x)
{
#if GENONLINE_SQRT_SSE2
	const __m128d v = _mm_set_sd(x);
	return _mm_cvtsd_f64(_mm_sqrt_sd(v, v));
#elif GENONLINE_SQRT_NEON
	return vget_lane_f64(vsqrt_f64(vdup_n_f64(x)), 0);
#elif defined(_M_IX86) || defined(__i386__)
	return gm_sqrt(x);
#else
	return sqrt(x);
#endif
}
