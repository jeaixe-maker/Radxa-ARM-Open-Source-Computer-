/*
 * Copyright (C) 2022-2024 Arm Limited.
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <unordered_map>
#include <string>
#include <array>

#include "libformat/mali_fourcc.h"
#include "libformat/mali_libformat.h"

#define STRINGIFY(x) #x
#define ENTRY(name, ...)                  \
	{                                     \
		DRM_FORMAT_##name,                \
		{                                 \
			STRINGIFY(DRM_FORMAT_##name), \
			{                             \
				__VA_ARGS__               \
			}                             \
		}                                 \
	}
#define ENTRY_ARM(name, ...)                  \
	{                                         \
		ARM_DRM_FORMAT_##name,                \
		{                                     \
			STRINGIFY(ARM_DRM_FORMAT_##name), \
			{                                 \
				__VA_ARGS__                   \
			}                                 \
		}                                     \
	}
#define ENTRY_ARM_PRIV(name, ...)                  \
	{                                              \
		ARM_PRIV_DRM_FORMAT_##name,                \
		{                                          \
			STRINGIFY(ARM_PRIV_DRM_FORMAT_##name), \
			{                                      \
				__VA_ARGS__                        \
			}                                      \
		}                                          \
	}

struct format_fields
{
	std::string name;
	struct mali_libformat_format_info format_info;
};

static std::unordered_map<unsigned int, format_fields> libformat_map = {

	/* clang-format off */
	/* RGB and color index formats */

	/* 8 bits per pixel formats. */
	ENTRY(R8,     1, { 8, 0, 0 }, { 0, 0, 0 }, 0, 1, { 1, 0, 0 }, { { { 1, 1 }, 1 } }, true, false, true, false),
	ENTRY(RGB332, 1, { 8, 0, 0 }, { 0, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 1 } }, true, false, false, false),
	ENTRY(BGR233, 1, { 8, 0, 0 }, { 0, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 1 } }, true, false, false, false),

	/* 16 bits per pixel formats. */
	ENTRY(R16,      1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 1, 0, 0 }, { { { 2, 2 }, 8 } }, true, false, true, false),
	ENTRY(RG88,     1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 2, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, true, false),
 	ENTRY(RGB565,   1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, true, false),
	ENTRY(BGR565,   1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, true, false),
	ENTRY(XRGB4444, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
	ENTRY(XBGR4444, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
	ENTRY(RGBX4444, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
	ENTRY(BGRX4444, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
	ENTRY(ARGB4444, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
	ENTRY(ABGR4444, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, true, false),
	ENTRY(RGBA4444, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
	ENTRY(BGRA4444, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
	ENTRY(XRGB1555, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
	ENTRY(XBGR1555, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
	ENTRY(RGBX5551, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
	ENTRY(BGRX5551, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
	ENTRY(ARGB1555, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
	ENTRY(ABGR1555, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, true, false),
	ENTRY(RGBA5551, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
	ENTRY(BGRA5551, 1, { 16, 0, 0 }, { 16, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
    ENTRY_ARM(R10X6,    1, { 16, 0, 0 }, { 0, 0, 0 }, 0, 1, { 1, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
    ENTRY_ARM(R12X4,    1, { 16, 0, 0 }, { 0, 0, 0 }, 0, 1, { 1, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),
    ENTRY_ARM(R14X2,    1, { 16, 0, 0 }, { 0, 0, 0 }, 0, 1, { 1, 0, 0 }, { { { 1, 1 }, 2 } }, true, false, false, false),

	/* 24 bits per pixel formats. */
	ENTRY(RGB888,    1, { 24, 0, 0 }, { 24, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 3 } }, true, false, true, false),
	ENTRY(BGR888,    1, { 24, 0, 0 }, { 24, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 3 } }, true, false, true, true),
	ENTRY(RGB888_A8, 2, { 24, 8, 0 }, { 24, 8, 0 }, 0, 1, { 3, 1, 0 }, { { { 1, 1 }, 3 }, { { 1, 1 }, 1 } }, false, false, true, false),

	/* 32 bits per pixel formats. */
	ENTRY(XRGB8888,    1, { 32, 0, 0 }, { 32, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, false, false),
	ENTRY(XBGR8888,    1, { 32, 0, 0 }, { 32, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, true, false),
	ENTRY(RGBX8888,    1, { 32, 0, 0 }, { 32, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, true, false),
	ENTRY(BGRX8888,    1, { 32, 0, 0 }, { 32, 0, 0 }, 0, 1, { 3, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, false, false),
	ENTRY(ARGB8888,    1, { 32, 0, 0 }, { 32, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, true, false),
	ENTRY(ABGR8888,    1, { 32, 0, 0 }, { 32, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, true, true),
	ENTRY(RGBA8888,    1, { 32, 0, 0 }, { 32, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, true, false),
	ENTRY(BGRA8888,    1, { 32, 0, 0 }, { 32, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, true, false),
	ENTRY(ARGB2101010, 1, { 32, 0, 0 }, { 32, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, false, false),
	ENTRY(ABGR2101010, 1, { 32, 0, 0 }, { 32, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, true, false),
	ENTRY(RGBA1010102, 1, { 32, 0, 0 }, { 32, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, false, false),
	ENTRY(BGRA1010102, 1, { 32, 0, 0 }, { 32, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, false, false),
	ENTRY(RG1616,      1, { 32, 0, 0 }, { 32, 0, 0 }, 0, 1, { 2, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, true, false),
	ENTRY(GR1616,      1, { 32, 0, 0 }, { 32, 0, 0 }, 0, 1, { 2, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, true, false),
    ENTRY_ARM(R10X6G10X6,  1, { 32, 0, 0 }, { 0, 0, 0 }, 0, 1, { 2, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, false, false),
    ENTRY_ARM(R12X4G12X4,  1, { 32, 0, 0 }, { 0, 0, 0 }, 0, 1, { 2, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, false, false),
    ENTRY_ARM(R14X2G14X2,  1, { 32, 0, 0 }, { 0, 0, 0 }, 0, 1, { 2, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, false, false),

	/* 64 bits per pixel formats. */
	ENTRY(ABGR16161616F,        1, { 64, 0, 0 }, { 64, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 8 } }, true, false, true, false),
	ENTRY(AXBXGXRX106106106106, 1, { 64, 0, 0 }, { 40, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 8 } }, true, false, true, true),
    ENTRY_ARM(R10X6G10X6B10X6A10X6, 1, { 64, 0, 0 }, { 0, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 8 } }, true, false, false, false),
    ENTRY_ARM(R12X4G12X4B12X4A12X4, 1, { 64, 0, 0 }, { 0, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 8 } }, true, false, false, false),
    ENTRY_ARM(R14X2G14X2B14X2A14X2, 1, { 64, 0, 0 }, { 0, 0, 0 }, 0, 1, { 4, 0, 0 }, { { { 1, 1 }, 8 } }, true, false, false, false),

	/* YUV formats */
	/* YUV 420 subsumpling. */
	ENTRY(Y0L2,         1, { 16, 0, 0 }, { 0, 0, 0 }, 420, 2, { 4, 0, 0 }, { { { 2, 2 }, 8 } }, true, false, false, false),
	ENTRY(YUV420_8BIT,  1, { 12, 0, 0 }, { 12, 0, 0 }, 420, 1, { 3, 0, 0 }, { { { 0, 0 }, 0 } }, false, false, true, false),
	ENTRY(YUV420_10BIT, 1, { 15, 0, 0 }, { 15, 0, 0 }, 420, 1, { 3, 0, 0 }, { { { 0, 0 }, 0 } }, false, false, true, false),
	ENTRY(NV12,         2, { 8, 16, 0 }, { 8, 16, 0 }, 420, 1, { 1, 2, 0 }, { { { 2, 2 }, 4 }, { { 1, 1 }, 2 } }, true, true, true, true),
	ENTRY(NV21,         2, { 8, 16, 0 }, { 8, 16, 0 }, 420, 1, { 1, 2, 0 }, { { { 2, 2 }, 4 }, { { 1, 1 }, 2 } }, true, false, true, true),
	/* Note for NV15: Libformat works in bytes, the block size and extent must be align to bytes granularity */
	ENTRY(NV15,         2, { 10, 20, 0 }, { 0, 0, 0 }, 420, 1, { 1, 2, 0 }, { { { 4, 2 }, 10 }, { { 2, 1 }, 5 } }, false, true, false, false),
	ENTRY(P010,         2, { 16, 32, 0 }, { 10, 20, 0 }, 420, 1, { 1, 2, 0 }, { { { 2, 2 }, 8 }, { { 1, 1 }, 4 } }, true, true, true, true),
	ENTRY(P016,         2, { 16, 32, 0 }, { 10, 20, 0 }, 420, 1, { 1, 2, 0 }, { { { 2, 2 }, 8 }, { { 1, 1 }, 4 } }, true, false, false, false),
	ENTRY(YUV420,       3, { 8, 8, 8 }, { 8, 8, 8 }, 420, 1, { 1, 1, 1 }, { { { 2, 2 }, 4 }, { { 1, 1 }, 1 }, { { 1, 1 }, 1 } }, true, false, false, true),
	ENTRY(YVU420,       3, { 8, 8, 8 }, { 8, 8, 8 }, 420, 1, { 1, 1, 1 }, { { { 2, 2 }, 4 }, { { 1, 1 }, 1 }, { { 1, 1 }, 1 } }, true, false, false, true),

	/* YUV 422 subsumpling. */
	ENTRY(YUYV,   1, { 16, 0, 0 }, { 16, 0, 0 }, 422, 1, { 3, 0, 0 }, { { { 2, 1 }, 4 } }, true, false, true, false),
	ENTRY(YVYU,   1, { 16, 0, 0 }, { 16, 0, 0 }, 422, 1, { 3, 0, 0 }, { { { 2, 1 }, 4 } }, true, false, false, false),
	ENTRY(UYVY,   1, { 16, 0, 0 }, { 16, 0, 0 }, 422, 1, { 3, 0, 0 }, { { { 2, 1 }, 4 } }, true, false, false, false),
	ENTRY(VYUY,   1, { 16, 0, 0 }, { 16, 0, 0 }, 422, 1, { 3, 0, 0 }, { { { 2, 1 }, 4 } }, true, false, false, false),
	ENTRY(Y210,   1, { 32, 0, 0 }, { 20, 0, 0 }, 422, 1, { 3, 0, 0 }, { { { 2, 1 }, 8 } }, true, false, true, false),
	ENTRY(P210,   2, { 16, 32, 0 }, { 10, 20, 0 }, 422, 1, { 1, 2, 0 }, { { { 2, 1 }, 4 }, { { 1, 1 }, 4 } }, true, false, true, true),
	ENTRY(NV16,   2, { 8, 16, 0 }, { 8, 16, 0 }, 422, 1, { 1, 2, 0 }, { { { 2, 1 }, 2 }, { { 1, 1 }, 2 } }, true, true, true, true),
	ENTRY(NV61,   2, { 8, 16, 0 }, { 8, 16, 0 }, 422, 1, { 1, 2, 0 }, { { { 2, 1 }, 2 }, { { 1, 1 }, 2 } }, true, false, false, false),
	ENTRY(YUV422, 3, { 8, 8, 8 }, { 16, 0, 0 }, 422, 1, { 1, 1, 1 }, { { { 2, 1 }, 1 }, { { 2, 1 }, 1 }, { { 1, 1 }, 1 } }, true, false, false, false),
	ENTRY(YVU422, 3, { 8, 8, 8 }, { 16, 0, 0 }, 422, 1, { 1, 1, 1 }, { { { 2, 1 }, 1 }, { { 2, 1 }, 1 }, { { 1, 1 }, 1 } }, true, false, false, false),

	/* YUV 444 subsumpling. */
	ENTRY(AYUV,   1, { 32, 0, 0 }, { 0, 0, 0 }, 444, 1, { 4, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, false, false),
	ENTRY(Y410,   1, { 32, 0, 0 }, { 0, 0, 0 }, 444, 1, { 4, 0, 0 }, { { { 1, 1 }, 4 } }, true, false, false, false),
	ENTRY(YUV444, 3, { 8, 8, 8 }, { 0, 0, 0 }, 444, 1, { 1, 1, 1 }, { { { 1, 1 }, 1 }, { { 1, 1 }, 1 }, { { 1, 1 }, 1 } }, true, false, false, true),
	ENTRY(YVU444, 3, { 8, 8, 8 }, { 0, 0, 0 }, 444, 1, { 1, 1, 1 }, { { { 1, 1 }, 1 }, { { 1, 1 }, 1 }, { { 1, 1 }, 1 } }, true, false, false, false),
	ENTRY(Q410,   3, { 16, 16, 16 }, { 0, 0, 0 }, 444, 1, { 1, 1, 1 }, { { { 1, 1 }, 2 }, { { 1, 1 }, 2 }, { { 1, 1 }, 2 } }, true, false, false, true),
	ENTRY(Q401,   3, { 16, 16, 16 }, { 0, 0, 0 }, 444, 1, { 1, 1, 1 }, { { { 1, 1 }, 2 }, { { 1, 1 }, 2 }, { { 1, 1 }, 2 } }, true, false, false, true),

	// /* Non upstreamed formats defined by Liformat. */
	ENTRY_ARM_PRIV(RAW10,    1, { 10, 0, 0 }, { 0, 0, 0 }, 0, 1, { 1, 0, 0 }, { { { 4, 2 }, 10 } }, true, false, false, false),
	ENTRY_ARM_PRIV(RAW12,    1, { 12, 0, 0 }, { 0, 0, 0 },0, 1, { 1, 0, 0 }, { { { 4, 2 }, 12 } }, true, false, false, false),
	ENTRY_ARM_PRIV(Y8,       1, { 8, 0, 0 }, { 8, 0, 0 }, 444, 1, { 1, 0, 0 }, { { { 2, 2 }, 4 } }, true, false, true, true),
	ENTRY_ARM_PRIV(Y16,      1, { 16, 0, 0 }, { 16, 0, 0 }, 444, 1, { 1, 0, 0 }, { { { 2, 2 }, 8 } }, true, false, true, false),

	// /* 40 bits per pixel formats. */
	ENTRY_ARM_PRIV(40BPP, 1, { 40, 0, 0 }, { 0, 0, 0 },0, 1, { 1, 0, 0 }, { { { 1, 1 }, 5 } }, true, false, false, false),

	/* Invalid format. */
	ENTRY(INVALID, 0, { 0, 0, 0 }, { 0, 0, 0 }, 0, 0, { 0, 0, 0 }, { { { 0, 0 }, 0 } }, false, false, false, false),
	/* clang-format on */
};

int mali_libformat_get_num_planes(uint32_t format)
{
	auto res = libformat_map.find(format);
	if (res != libformat_map.end())
	{
		return res->second.format_info.num_of_planes;
	}
	return 0;
}

mali_libformat_error mali_libformat_get_bits_per_pixel(uint32_t format, uint32_t bpp[MALI_LIBFORMAT_MAX_PLANES])
{
	auto res = libformat_map.find(format);
	if (res != libformat_map.end())
	{
		for (int plane = 0; plane < MALI_LIBFORMAT_MAX_PLANES; plane++)
		{
			bpp[plane] = res->second.format_info.bits_per_pixel[plane];
		}
		return MALI_LIBFORMAT_ERROR_NONE;
	}
	return MALI_LIBFORMAT_ERROR_INVALID;
}

mali_libformat_error mali_libformat_get_bits_per_pixel_afbc(uint32_t format,
                                                            uint32_t bpp_afbc[MALI_LIBFORMAT_MAX_PLANES])
{
	auto res = libformat_map.find(format);
	if (res != libformat_map.end())
	{
		for (int plane = 0; plane < MALI_LIBFORMAT_MAX_PLANES; plane++)
		{
			bpp_afbc[plane] = res->second.format_info.bits_per_pixel_afbc[plane];
		}
		return MALI_LIBFORMAT_ERROR_NONE;
	}
	return MALI_LIBFORMAT_ERROR_INVALID;
}
const char *mali_libformat_to_string(uint32_t format)
{
	auto res = libformat_map.find(format);
	if (res != libformat_map.end())
	{
		return (res->second.name).c_str();
	}
	return "UNKNOWN-FOURCC";
}

bool mali_libformat_is_yuv(uint32_t format)
{
	auto res = libformat_map.find(format);
	if (res != libformat_map.end())
	{
		return res->second.format_info.yuv_subsampling;
	}
	return false;
}

int mali_libformat_get_yuv_subsampling(uint32_t format)
{
	auto res = libformat_map.find(format);
	if (res != libformat_map.end())
	{
		return res->second.format_info.yuv_subsampling;
	}
	return 0;
}

mali_libformat_error mali_libformat_get_components_per_plane(uint32_t fourcc, int plane, int *num_of_components)
{
	auto res = libformat_map.find(fourcc);

	if (res == libformat_map.end() || plane < 0 || plane > 3)
	{
		return MALI_LIBFORMAT_ERROR_INVALID;
	}
	else
	{
		*num_of_components = libformat_map[fourcc].format_info.num_of_components[plane];
	}
	return MALI_LIBFORMAT_ERROR_NONE;
}

mali_libformat_error mali_libformat_get_format_info(uint32_t fourcc, struct mali_libformat_format_info *info)
{
	auto res = libformat_map.find(fourcc);
	if (res != libformat_map.end())
	{
		*info = (struct mali_libformat_format_info)res->second.format_info;
		return MALI_LIBFORMAT_ERROR_NONE;
	}
	return MALI_LIBFORMAT_ERROR_INVALID;
}
