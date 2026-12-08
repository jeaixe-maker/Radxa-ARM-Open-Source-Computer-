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

#include <array>
#include <iostream>
#include <vector>
#include <algorithm>
#include "libformat/mali_fourcc.h"
#include "libformat/mali_libformat.h"

#define MALI_LIBFORMAT_HW_ALIGNMENT_YUV 128
#define MALI_LIBFORMAT_HW_ALIGNMENT_RGB 64
#define MALI_LIBFORMAT_AFBC_HEADER_BUFFER_BYTES_PER_BLOCKENTRY 16
#define MALI_LIBFORMAT_AFBC_TILED_HEADERS_SIZE 4096
#define MALI_LIBFORMAT_AFBC_NON_TILED_HEADERS_SIZE 1024
#define MALI_LIBFORMAT_AFBC_PLANE_ALIGNMENT 1024
#define MALI_LIBFORMAT_AFBC_TILED_PLANE_ALIGNMENT (4 * MALI_LIBFORMAT_AFBC_PLANE_ALIGNMENT)
/*
 * According to the spec AFBC can't support total buffer size (header + body)
 * bigger than (2ˆ32 - 1), for YUV420 the max size is (2ˆ28 - 1).
 */
#define MALI_LIBFORMAT_AFBC_MAX_PLANE_SIZE ((1ULL << 32) - 1)
#define MALI_LIBFORMAT_AFBC_YUV420_MAX_PLANE_SIZE ((1ULL << 28) - 1)

#define MALI_LIBFORMAT_DEFAULT_ALIGNMENT 1

#define MALI_LIBFORMAT_PIXEL_NUM_IN_BLOCK_AFBC 256
/* Used when the afbc_bits_per_pixel are less or equal to 32 bits */
#define MALI_LIBFORMAT_AFBC_TILE_SIZE_8 8
/* Used when the afbc_bits_per_pixel are more than to 32 bits */
#define MALI_LIBFORMAT_AFBC_TILE_SIZE_4 4
#define MALI_LIBFORMAT_AFBC_NON_TILED_SIZE 0
#define MALI_LIBFORMAT_PIXEL_NUM_IN_BLOCK_BLOCK_LINEAR 256
#define MALI_LIBFORMAT_BITS_IN_BYTE 8

#define MALI_LIBFORMAT_1_PLANE 1
#define MALI_LIBFORMAT_2_PLANES 2
#define MALI_LIBFORMAT_3_PLANES 3

#define MALI_LIBFORMAT_BPP_P0_DEF_VAL 8

/* clang-format off */
constexpr mali_libformat_extent MALI_LIBFORMAT_BLOCK_LINEAR_PIXEL_BLOCK = {16, 16};
/* clang-format on */

uint64_t align(uint64_t x, uint32_t to)
{
	return (((x + to - 1) / (to)) * to);
}

uint32_t align(uint32_t x, uint32_t to)
{
	return (((x + to - 1) / (to)) * to);
}

mali_libformat_extent align(mali_libformat_extent x, mali_libformat_extent to)
{
	return mali_libformat_extent{ align(x.width, to.width), align(x.height, to.height) };
}

mali_libformat_extent operator*(const mali_libformat_extent &a, const mali_libformat_extent &b)
{
	return { a.width * b.width, a.height * b.height };
}

mali_libformat_extent operator/(const mali_libformat_extent &a, const mali_libformat_extent &b)
{
	return { a.width / b.width, a.height / b.height };
}

mali_libformat_extent operator+(const mali_libformat_extent &a, const mali_libformat_extent &b)
{
	return { a.width + b.width, a.height + b.height };
}

bool operator==(const mali_libformat_extent &a, const mali_libformat_extent &b)
{
	return (a.width == b.width && a.height == b.height);
}

bool operator!=(const mali_libformat_extent &a, const mali_libformat_extent &b)
{
	return (a.width != b.width || a.height != b.height);
}

bool operator==(const mali_libformat_layout_block &a, const mali_libformat_layout_block &b)
{
	return (a.extent.height == b.extent.height && a.extent.width == b.extent.width && a.size == b.size);
}

bool operator!=(const mali_libformat_layout_block &a, const mali_libformat_layout_block &b)
{
	return (a.extent.height != b.extent.height || a.extent.width != b.extent.width || a.size != b.size);
}

/****************************************************************************************************/
/************************************ Internal functions ********************************************/
/****************************************************************************************************/

/* Returns true if the modifier describes an AFBC format. */
static bool mali_libformat_is_afbc_modifier(uint64_t modifier)
{
	uint32_t vendor = fourcc_mod_code_get_vendor(modifier);
	uint32_t type = fourcc_mod_code_get_type(modifier);
	return DRM_FORMAT_MOD_VENDOR_ARM == vendor && DRM_FORMAT_MOD_ARM_TYPE_AFBC == type;
}

/* Returns true if the modifier describes an AFRC format. */
static bool mali_libformat_is_afrc_modifier(uint64_t modifier)
{
	uint32_t vendor = fourcc_mod_code_get_vendor(modifier);
	uint32_t type = fourcc_mod_code_get_type(modifier);
	return DRM_FORMAT_MOD_VENDOR_ARM == vendor && DRM_FORMAT_MOD_ARM_TYPE_AFRC == type;
}

/* Returns true if the modifier describes an 16x16 block linear format. */
static bool mali_libformat_is_block_linear_modifier(uint64_t modifier)
{
	return modifier == DRM_FORMAT_MOD_GENERIC_16_16_TILE;
}

static mali_libformat_error mali_libformat_get_afrc_paging_tile_dimensions(uint64_t modifier, uint32_t *width,
                                                                           uint32_t *height)
{
	if (!mali_libformat_is_afrc_modifier(modifier))
	{
		return MALI_LIBFORMAT_ERROR_INVALID;
	}

	if (modifier & AFRC_FORMAT_MOD_LAYOUT_SCAN)
	{
		*width = 16;
		*height = 4;
	}
	else
	{
		*width = 8;
		*height = 8;
	}

	return MALI_LIBFORMAT_ERROR_NONE;
}

static mali_libformat_error mali_libformat_get_afrc_clump_dimensions(uint32_t fourcc, uint64_t modifier, int plane,
                                                                     uint32_t *width, uint32_t *height)
{
	int num_of_components = 0;

	if ((mali_libformat_get_components_per_plane(fourcc, plane, &num_of_components)) != MALI_LIBFORMAT_ERROR_NONE ||
	    (!mali_libformat_is_afrc_modifier(modifier)))
	{
		return MALI_LIBFORMAT_ERROR_INVALID;
	}
	switch (num_of_components)
	{
	case 1:
		/* If there is a single component in a plane, the tile clump dimensions match paging tile dimensions */
		return mali_libformat_get_afrc_paging_tile_dimensions(modifier, width, height);
	case 2:
		*width = 8;
		*height = 4;
		break;
	case 3:
	case 4:
		*width = 4;
		*height = 4;
		break;
	default:
		return MALI_LIBFORMAT_ERROR_INVALID;
	}

	return MALI_LIBFORMAT_ERROR_NONE;
}

static mali_libformat_extent mali_libformat_afbc_get_superblock_size_extent(uint64_t modifier, int plane_index,
                                                                            bool tiled_headers)
{
	switch (AFBC_FORMAT_MOD_BLOCK_SIZE_MASK & modifier)
	{
	case AFBC_FORMAT_MOD_BLOCK_SIZE_16x16:
		return { 16, 16 };
	case AFBC_FORMAT_MOD_BLOCK_SIZE_32x8:
		return { 32, static_cast<uint32_t>(tiled_headers ? 8 : 16) };
	case AFBC_FORMAT_MOD_BLOCK_SIZE_64x4:
		return { 64, 4 };
	case AFBC_FORMAT_MOD_BLOCK_SIZE_32x8_64x4:
		switch (plane_index)
		{
		case 0:
			return { 32, 8 };
		default:
			return { 64, 4 };
		}
	default:
		return { 0, 0 };
	}
}

static mali_libformat_afbc_factors mali_libformat_afbc_calc_width_height_factors(mali_libformat_extent block_extent,
                                                                                 uint32_t afbc_tiled_headers_size,
                                                                                 bool is_afbc_padded, bool is_yuv)
{
	auto factor = mali_libformat_afbc_factors{};
	uint32_t num_blk_align_w = 0;

	/* AFBC Padding fix */
	if (is_afbc_padded && !is_yuv)
	{
		/*
		 * Align to 4 blocks in width --> 64-byte.
		 * Assuming 16-byte header per super block.
		 */
		num_blk_align_w = 4;
	}
	auto padded_width = num_blk_align_w * block_extent.width;

	auto afbc_tile = block_extent;
	if (afbc_tiled_headers_size)
	{
		afbc_tile.width *= afbc_tiled_headers_size;
		afbc_tile.height *= afbc_tiled_headers_size;
	}

	/*
	 * Calculate width factor according to the maximum between the
	 * AFBC Padding fix and the afbc_tile.width size.
	 */
	factor.width = (std::max(static_cast<int>(padded_width), static_cast<int>(afbc_tile.width))) / block_extent.width;
	/*
	 * Calculate height factor according to the afbc_tile.height size;
	 * Can result as '1' or afbc_tiled_headers_size.
	 */
	factor.height = (afbc_tile.height / block_extent.height);

	return factor;
}

static mali_libformat_layout mali_libformat_afbc_interleaved(mali_libformat_extent block_extent,
                                                             uint32_t afbc_tiled_headers_size, bool double_body,
                                                             bool is_superblock_wide,
                                                             uint32_t uncompressed_packed_block_size,
                                                             bool is_afbc_padded, bool is_yuv, uint32_t tile_size = 1)
{
	uint32_t header_size = MALI_LIBFORMAT_AFBC_HEADER_BUFFER_BYTES_PER_BLOCKENTRY;
	uint32_t afbc_bpp =
	    uncompressed_packed_block_size * MALI_LIBFORMAT_BITS_IN_BYTE / MALI_LIBFORMAT_PIXEL_NUM_IN_BLOCK_AFBC;
	uint32_t wide_block_non_tiled_alignment = 1;
	mali_libformat_afbc_factors factor = {};

	if (is_superblock_wide && !afbc_tiled_headers_size)
	{
		/*
		 * For this case, the block extent was changed in
		 * 'mali_libformat_afbc_get_superblock_size_extent'
		 * from 32x8 to 32x16. Therefore we need to fix
		 * the size of the block
		 */
		wide_block_non_tiled_alignment = 2;
	}

	uncompressed_packed_block_size *= wide_block_non_tiled_alignment;
	uncompressed_packed_block_size = align(uncompressed_packed_block_size, 128);
	header_size *= wide_block_non_tiled_alignment;

	if (double_body)
	{
		uncompressed_packed_block_size = 2 * uncompressed_packed_block_size;
	}

	factor =
	    mali_libformat_afbc_calc_width_height_factors(block_extent, afbc_tiled_headers_size, is_afbc_padded, is_yuv);

	/* Adjusting block extents sizes according to the calculated factors */
	block_extent.width *= factor.width;
	block_extent.height *= factor.height;

	/* Adjusting data and header sizes according to the calculated factors */
	uncompressed_packed_block_size *= (factor.width * factor.height);
	header_size *= (factor.width * factor.height);

	return mali_libformat_layout{ 2,
		                          {
		                              mali_libformat_layout_block{
		                                  block_extent,
		                                  header_size,
		                              },
		                              mali_libformat_layout_block{
		                                  block_extent,
		                                  uncompressed_packed_block_size,
		                              },
		                          },
		                          { 1, 1 },
		                          { 1, 1 },
		                          {
		                              afbc_tiled_headers_size ? (uint32_t)MALI_LIBFORMAT_AFBC_TILED_HEADERS_SIZE :
		                                                        (uint32_t)MALI_LIBFORMAT_AFBC_NON_TILED_HEADERS_SIZE,
		                              afbc_tiled_headers_size ? (uint32_t)MALI_LIBFORMAT_AFBC_TILED_HEADERS_SIZE :
		                                                        (uint32_t)MALI_LIBFORMAT_DEFAULT_ALIGNMENT,
		                          },
		                          {
		                              { 1, 1 },
		                              { 1, 1 },
		                          },
		                          tile_size,
		                          {
		                              true,
		                              { afbc_bpp },
		                              MALI_LIBFORMAT_AFBC_MAX_PLANE_SIZE,
		                          },
		                          MALI_LIBFORMAT_BPP_P0_DEF_VAL };
}

static mali_libformat_layout mali_libformat_afbc_semiplanar(
    mali_libformat_extent block_size0, mali_libformat_extent block_size1, bool double_body, bool is_superblock_wide,
    bool is_afbc_padded, bool is_yuv, uint32_t afbc_tiled_headers_size, uint32_t uncompressed_packed_block_size_plane0,
    uint32_t uncompressed_packed_block_size_plane1, mali_libformat_extent subsample = { 1, 1 })
{
	uint32_t header_size0 = MALI_LIBFORMAT_AFBC_HEADER_BUFFER_BYTES_PER_BLOCKENTRY;
	uint32_t header_size1 = MALI_LIBFORMAT_AFBC_HEADER_BUFFER_BYTES_PER_BLOCKENTRY;
	auto layout = mali_libformat_layout{};
	uint32_t afbc_bpp_luma = uncompressed_packed_block_size_plane0 * 8 / 256;
	uint32_t afbc_bpp_chroma = uncompressed_packed_block_size_plane1 * 8 / 256;
	uint32_t wide_block_non_tiled_alignment = 1;
	mali_libformat_afbc_factors factor0 = {};
	mali_libformat_afbc_factors factor1 = {};
	uint32_t plane_alignment =
	    afbc_tiled_headers_size ? MALI_LIBFORMAT_AFBC_TILED_PLANE_ALIGNMENT : MALI_LIBFORMAT_AFBC_PLANE_ALIGNMENT;

	if (is_superblock_wide && !afbc_tiled_headers_size)
	{
		/*
		 * For this case, the block extent was changed in
		 * 'mali_libformat_afbc_get_superblock_size_extent'
		 * from 32x8 to 32x16. Therefore we need to fix
		 * the size of the block
		 */
		wide_block_non_tiled_alignment = 2;
	}

	uncompressed_packed_block_size_plane0 *= wide_block_non_tiled_alignment;
	uncompressed_packed_block_size_plane0 = align(uncompressed_packed_block_size_plane0, 128);
	uncompressed_packed_block_size_plane1 = align(uncompressed_packed_block_size_plane1, 128);
	header_size0 *= wide_block_non_tiled_alignment;

	if (double_body)
	{
		uncompressed_packed_block_size_plane0 = 2 * uncompressed_packed_block_size_plane0;
		uncompressed_packed_block_size_plane1 = 2 * uncompressed_packed_block_size_plane1;
	}

	factor0 =
	    mali_libformat_afbc_calc_width_height_factors(block_size0, afbc_tiled_headers_size, is_afbc_padded, is_yuv);
	factor1 =
	    mali_libformat_afbc_calc_width_height_factors(block_size1, afbc_tiled_headers_size, is_afbc_padded, is_yuv);

	/* Adjusting block extents sizes according to the calculated factors */
	block_size0.width *= factor0.width;
	block_size1.width *= factor1.width;
	block_size0.height *= factor0.height;
	block_size1.height *= factor1.height;

	/* Adjusting data and header sizes according to the calculated factors */
	uncompressed_packed_block_size_plane0 *= (factor0.width * factor0.height);
	uncompressed_packed_block_size_plane1 *= (factor1.width * factor1.height);
	header_size0 *= (factor0.width * factor0.height);
	header_size1 *= (factor1.width * factor1.height);

	/* Header internal plane */
	layout.plane_subsample[layout.num_planes] = { 1, 1 };
	layout.total_size_alignment[layout.num_planes] = 1;
	layout.plane_size_alignment[layout.num_planes] = plane_alignment;
	layout.plane_block_info[layout.num_planes++] = { block_size0, header_size0 };

	/* Plane 0 body*/
	layout.plane_subsample[layout.num_planes] = { 1, 1 };
	layout.total_size_alignment[layout.num_planes] = 1;
	layout.plane_size_alignment[layout.num_planes] = plane_alignment;
	layout.plane_block_info[layout.num_planes++] = { block_size0, uncompressed_packed_block_size_plane0 };

	/* Header internal plane */
	layout.plane_subsample[layout.num_planes] = subsample;
	layout.total_size_alignment[layout.num_planes] = 1;
	layout.plane_size_alignment[layout.num_planes] = plane_alignment;
	layout.plane_block_info[layout.num_planes++] = { block_size1, header_size1 };

	/* Plane 1 body */
	layout.plane_subsample[layout.num_planes] = subsample;
	layout.total_size_alignment[layout.num_planes] = 1;
	layout.plane_size_alignment[layout.num_planes] = plane_alignment;
	layout.plane_block_info[layout.num_planes++] = { block_size1, uncompressed_packed_block_size_plane1 };

	layout.ip_pixel_align = { 1, 1 };
	layout.tile_size = 1;
	layout.afbc_info.is_afbc = true;
	layout.afbc_info.bpp[0] = afbc_bpp_luma;
	layout.afbc_info.bpp[1] = afbc_bpp_chroma;
	layout.afbc_info.plane_limit = MALI_LIBFORMAT_AFBC_MAX_PLANE_SIZE;

	layout.bits_per_pixel_p0 = MALI_LIBFORMAT_BPP_P0_DEF_VAL;

	return layout;
}

/*
 * The start of each AFRC body buffer must be aligned on the AFRC body buffer alignment granule.
 * The AFRC body buffer alignment granule varies depending on the coding unit size:
 * For body buffers with a 16 byte coding unit size, the body buffer alignment granule is 1KB.
 * For body buffers with a 24 byte coding unit size, the body buffer alignment granule is 512 bytes.
 * For body buffers with a 32 byte coding unit size, the body buffer alignment granule is 2KB.
 */
static int mali_libformat_afrc_align_to(int compressed_size)
{
	switch (compressed_size)
	{
	case 16:
		return 1024;
	case 24:
		return 512;
	case 32:
		return 2048;
	default:
		return 0;
	}
}

static mali_libformat_layout mali_libformat_linear_interleaved(uint32_t size, mali_libformat_extent block,
                                                               uint32_t tile_size, mali_libformat_extent ip_pixel_align)
{
	return mali_libformat_layout{ 1,
		                          {
		                              mali_libformat_layout_block{ block, size },
		                          },
		                          ip_pixel_align,
		                          { 1 },
		                          {
		                              1,
		                          },
		                          {
		                              { 1, 1 },
		                          },
		                          tile_size,
		                          {
		                              false,
		                              { 0 },
		                          },
		                          MALI_LIBFORMAT_BPP_P0_DEF_VAL };
}

static mali_libformat_layout mali_libformat_linear_semiplanar(
    uint32_t y_size, uint32_t uv_size, mali_libformat_extent block_y = { 1, 1 },
    mali_libformat_extent block_uv = { 1, 1 }, uint32_t alignment = 1, mali_libformat_extent subsample = { 2, 2 },
    mali_libformat_extent extend_align_block_in_pixels = { 1, 1 }, uint32_t tile_size = 1)
{
	return mali_libformat_layout{ 2,
		                          {
		                              mali_libformat_layout_block{ block_y, y_size },
		                              mali_libformat_layout_block{ block_uv, uv_size },
		                          },
		                          extend_align_block_in_pixels,
		                          { 1, 1 },
		                          {
		                              alignment,
		                              alignment,
		                          },
		                          {
		                              { 1, 1 },
		                              subsample,
		                          },
		                          tile_size,
		                          {
		                              false,
		                              { 0 },
		                          },
		                          MALI_LIBFORMAT_BPP_P0_DEF_VAL };
}

static mali_libformat_layout mali_libformat_linear_planar(
    uint32_t y_size, uint32_t u_size, uint32_t v_size, mali_libformat_extent block_extent_y = { 1, 1 },
    mali_libformat_extent block_extent_u = { 1, 1 }, mali_libformat_extent block_extent_v = { 1, 1 },
    uint32_t alignment = 1, mali_libformat_extent subsample = { 1, 1 }, uint32_t tile_size = 1,
    mali_libformat_extent extend_align_block_in_pixels = { 1, 1 })
{
	return mali_libformat_layout{ 3,
		                          {
		                              mali_libformat_layout_block{ block_extent_y, y_size },
		                              mali_libformat_layout_block{ block_extent_u, u_size },
		                              mali_libformat_layout_block{ block_extent_v, v_size },
		                          },
		                          extend_align_block_in_pixels,
		                          { 1, 1, 1 },
		                          {
		                              alignment,
		                              alignment,
		                              alignment,
		                          },
		                          {
		                              { 1, 1 },
		                              subsample,
		                              subsample,
		                          },
		                          tile_size,
		                          {
		                              false,
		                              { 0 },
		                          },
		                          MALI_LIBFORMAT_BPP_P0_DEF_VAL };
}

/**
 * @brief calculates and returns the
 * compressed size in bytes according to the AFRC modifier and plane index.
 * The possible return values are 16/24/32 bytes.
 *
 * @param modifier Modifier value.
 * @param plane_id The plane index of the format, can be one of (0/1/2).
 *
 * @return compressed size in bytes, -1 on failure.
 *
 */
static int mali_libformat_afrc_get_compressed_size(uint64_t modifier, int plane_id)
{
	switch (plane_id)
	{
	case 0:
		return (8 + 8 * (modifier & AFRC_FORMAT_MOD_CU_SIZE_P0(AFRC_FORMAT_MOD_CU_SIZE_MASK)));
	case 1:
	case 2:
		return (8 + 8 * ((modifier & AFRC_FORMAT_MOD_CU_SIZE_P12(AFRC_FORMAT_MOD_CU_SIZE_MASK)) >> 4));
	default:
		return -1;
	}
}

/**
 * @brief Returns the subsample factor extent per plane and format.
 * Can be one of {1,1}, {2,1}, {2,2}, {4,1}, {4,4}.
 *
 * @param format DRM fourcc format.
 * @param plane  Plane index of the format, can be one of (0/1/2).
 *
 * @return subsample factor extent.
 */
static mali_libformat_extent mali_libformat_get_subsample_extent_for_plane(uint32_t format, int plane)
{
	if (plane == 0)
	{
		return { 1, 1 };
	}
	else
	{
		auto subsampling = mali_libformat_get_yuv_subsampling(format);
		switch (subsampling)
		{
		case 420:
			return { 2, 2 };
		case 422:
			return { 2, 1 };
		case 410:
			return { 4, 4 };
		case 411:
			return { 4, 1 };
		case 444:
		default:
			return { 1, 1 };
		}
	}
}

/**
 * @brief Calculates and returns the greatest common divisor of 2 numbers.
 *
 * @param a First number.
 * @param b Second number.
 *
 * @return greatest common divisor of a and b.
 */
static uint32_t mali_libformat_gcd(uint32_t a, uint32_t b)
{
	uint32_t remainder;

	if (a == b)
	{
		return a;
	}
	else if (a < b)
	{
		std::swap(a, b);
	}

	while (b != 0)
	{
		remainder = a % b;
		a = b;
		b = remainder;
	}

	return a;
}

/**
 * @brief Calculates and returns the least common multiple of 2 numbers.
 *
 * @param a First number.
 * @param b Second number.
 *
 * @return least common multiple of a and b.
 */
static int mali_libformat_lcm(uint32_t a, uint32_t b)
{
	if (a != 0 && b != 0)
	{
		return (a * b) / mali_libformat_gcd(a, b);
	}

	return std::max(static_cast<int>(a), static_cast<int>(b));
}

static uint32_t mali_libformat_get_mali_stride_alignment_per_plane(bool is_yuv_format, bool optimize_for_mali,
                                                                   uint32_t plane_bpp,
                                                                   uint32_t optimize_for_pixel_width)
{
	uint32_t mali_hw_align = 0;
	if (optimize_for_mali)
	{
		mali_hw_align = is_yuv_format ? MALI_LIBFORMAT_HW_ALIGNMENT_YUV : MALI_LIBFORMAT_HW_ALIGNMENT_RGB;
	}

	uint32_t pixel_width_align = 0;
	if (optimize_for_pixel_width)
	{
		if ((plane_bpp * optimize_for_pixel_width) % 8 != 0)
		{
			return 0;
		}
		pixel_width_align = (plane_bpp * optimize_for_pixel_width) / 8;
	}

	return std::max(1, mali_libformat_lcm(mali_hw_align, pixel_width_align));
}

/****************************************************************************************************/
/************************************ Public functions **********************************************/
/****************************************************************************************************/

mali_libformat_error mali_libformat_get_mali_stride_alignment(
    uint32_t fourcc, uint64_t modifier, uint32_t stride_alignment[MALI_LIBFORMAT_MAX_ALLOCATION_PLANES],
    bool optimize_for_mali, uint32_t optimize_for_pixel_width)
{
	if (modifier == DRM_FORMAT_MOD_LINEAR)
	{
		uint32_t bpp_arr[MALI_LIBFORMAT_MAX_PLANES];
		auto ret = mali_libformat_get_bits_per_pixel(fourcc, bpp_arr);
		if (ret != MALI_LIBFORMAT_ERROR_NONE)
		{
			return MALI_LIBFORMAT_ERROR_INVALID;
		}
		auto is_yuv_format = mali_libformat_is_yuv(fourcc);

		for (int plane = 0; plane < MALI_LIBFORMAT_MAX_PLANES; plane++)
		{
			stride_alignment[plane] = mali_libformat_get_mali_stride_alignment_per_plane(
			    is_yuv_format, optimize_for_mali, bpp_arr[plane], optimize_for_pixel_width);

			/*
			 * Check that there isn't alignment with 0 - this will cause segmentation fault.
			 */
			if (stride_alignment[plane] == 0)
			{
				return MALI_LIBFORMAT_ERROR_INVALID;
			}
		}
	}
	else
	{
		for (int plane = 0; plane < MALI_LIBFORMAT_MAX_ALLOCATION_PLANES; plane++)
		{
			stride_alignment[plane] = 1;
		}
	}
	return MALI_LIBFORMAT_ERROR_NONE;
}

mali_libformat_error mali_libformat_get_layout(mali_libformat_layout *layout, uint32_t fourcc, uint64_t modifier,
                                               mali_libformat_extent ip_align_in_pixels, bool is_afbc_padded)
{
	if (layout == NULL)
	{
		return MALI_LIBFORMAT_ERROR_NO_RESOURCE;
	}

	struct mali_libformat_format_info format_info;
	auto libformat_err = mali_libformat_get_format_info(fourcc, &format_info);
	if (libformat_err != MALI_LIBFORMAT_ERROR_NONE)
	{
		return libformat_err;
	}

	*layout = {};
	auto subsample_extent = mali_libformat_get_subsample_extent_for_plane(fourcc, MALI_LIBFORMAT_PLANE1);
	if (modifier == DRM_FORMAT_MOD_LINEAR)
	{
		if (format_info.is_linear == true)
		{
			switch (format_info.num_of_planes)
			{
			case MALI_LIBFORMAT_1_PLANE:
				*layout = mali_libformat_linear_interleaved(format_info.layout_block_info[MALI_LIBFORMAT_PLANE0].size,
				                                            format_info.layout_block_info[MALI_LIBFORMAT_PLANE0].extent,
				                                            format_info.tile_size, ip_align_in_pixels);
				break;
			case MALI_LIBFORMAT_2_PLANES:
				*layout = mali_libformat_linear_semiplanar(
				    format_info.layout_block_info[MALI_LIBFORMAT_PLANE0].size,
				    format_info.layout_block_info[MALI_LIBFORMAT_PLANE1].size,
				    format_info.layout_block_info[MALI_LIBFORMAT_PLANE0].extent,
				    format_info.layout_block_info[MALI_LIBFORMAT_PLANE1].extent, MALI_LIBFORMAT_DEFAULT_ALIGNMENT,
				    mali_libformat_get_subsample_extent_for_plane(fourcc, MALI_LIBFORMAT_PLANE1));
				break;
			case MALI_LIBFORMAT_3_PLANES:
				*layout = mali_libformat_linear_planar(format_info.layout_block_info[MALI_LIBFORMAT_PLANE0].size,
				                                       format_info.layout_block_info[MALI_LIBFORMAT_PLANE1].size,
				                                       format_info.layout_block_info[MALI_LIBFORMAT_PLANE2].size,
				                                       format_info.layout_block_info[MALI_LIBFORMAT_PLANE0].extent,
				                                       format_info.layout_block_info[MALI_LIBFORMAT_PLANE1].extent,
				                                       format_info.layout_block_info[MALI_LIBFORMAT_PLANE2].extent,
				                                       MALI_LIBFORMAT_DEFAULT_ALIGNMENT, subsample_extent,
				                                       format_info.tile_size, ip_align_in_pixels);
				break;
			default:
				return MALI_LIBFORMAT_ERROR_NOT_SUPPORTED;
			}

			layout->bits_per_pixel_p0 = format_info.bits_per_pixel[MALI_LIBFORMAT_PLANE0];

			return MALI_LIBFORMAT_ERROR_NONE;
		}

		return MALI_LIBFORMAT_ERROR_NOT_SUPPORTED;
	}
	else if (mali_libformat_is_afbc_modifier(modifier))
	{
		if (format_info.is_afbc == true)
		{
			bool is_tiled = modifier & AFBC_FORMAT_MOD_TILED;
			bool is_double_body = modifier & AFBC_FORMAT_MOD_DB;
			bool is_superblock_wide = ((AFBC_FORMAT_MOD_BLOCK_SIZE_MASK & modifier) == AFBC_FORMAT_MOD_BLOCK_SIZE_32x8);
			auto extent0 = mali_libformat_afbc_get_superblock_size_extent(modifier, MALI_LIBFORMAT_PLANE0, is_tiled);
			auto extent1 = mali_libformat_afbc_get_superblock_size_extent(modifier, MALI_LIBFORMAT_PLANE1, is_tiled);
			bool is_yuv = mali_libformat_is_yuv(fourcc);
			uint32_t afbc_tiled_headers_size;

			if (is_tiled == true)
			{
				afbc_tiled_headers_size = (format_info.bits_per_pixel_afbc[MALI_LIBFORMAT_PLANE0] > 32) ?
				                              MALI_LIBFORMAT_AFBC_TILE_SIZE_4 :
				                              MALI_LIBFORMAT_AFBC_TILE_SIZE_8;
			}
			else
			{
				afbc_tiled_headers_size = MALI_LIBFORMAT_AFBC_NON_TILED_SIZE;
			}

			switch (format_info.num_of_planes)
			{
			case MALI_LIBFORMAT_1_PLANE:
				*layout = mali_libformat_afbc_interleaved(
				    extent0, afbc_tiled_headers_size, is_double_body, is_superblock_wide,
				    (MALI_LIBFORMAT_PIXEL_NUM_IN_BLOCK_AFBC * format_info.bits_per_pixel_afbc[MALI_LIBFORMAT_PLANE0] /
				     MALI_LIBFORMAT_BITS_IN_BYTE),
				    is_afbc_padded, is_yuv);

				break;
			case MALI_LIBFORMAT_2_PLANES:
				if (fourcc == DRM_FORMAT_RGB888_A8)
				{
					*layout = mali_libformat_afbc_semiplanar(extent0, extent1, is_double_body, is_superblock_wide,
					                                         is_afbc_padded, is_yuv, afbc_tiled_headers_size,
					                                         (MALI_LIBFORMAT_PIXEL_NUM_IN_BLOCK_AFBC *
					                                          format_info.bits_per_pixel_afbc[MALI_LIBFORMAT_PLANE0] /
					                                          MALI_LIBFORMAT_BITS_IN_BYTE),
					                                         MALI_LIBFORMAT_PIXEL_NUM_IN_BLOCK_AFBC);
				}
				else
				{
					if (!is_tiled)
					{
						return MALI_LIBFORMAT_ERROR_INVALID;
					}
					*layout = mali_libformat_afbc_semiplanar(
					    extent0, extent1, is_double_body, is_superblock_wide, is_afbc_padded, is_yuv,
					    afbc_tiled_headers_size,
					    (MALI_LIBFORMAT_PIXEL_NUM_IN_BLOCK_AFBC *
					     format_info.bits_per_pixel_afbc[MALI_LIBFORMAT_PLANE0] / MALI_LIBFORMAT_BITS_IN_BYTE),
					    (MALI_LIBFORMAT_PIXEL_NUM_IN_BLOCK_AFBC *
					     format_info.bits_per_pixel_afbc[MALI_LIBFORMAT_PLANE1] / MALI_LIBFORMAT_BITS_IN_BYTE),
					    mali_libformat_get_subsample_extent_for_plane(fourcc, MALI_LIBFORMAT_PLANE1));
				}
				break;
			default:
				return MALI_LIBFORMAT_ERROR_NOT_SUPPORTED;
			}

			layout->bits_per_pixel_p0 = format_info.bits_per_pixel[MALI_LIBFORMAT_PLANE0];
			if (mali_libformat_get_yuv_subsampling(fourcc) == 420)
			{
				layout->afbc_info.plane_limit = MALI_LIBFORMAT_AFBC_YUV420_MAX_PLANE_SIZE;
			}

			return MALI_LIBFORMAT_ERROR_NONE;
		}

		return MALI_LIBFORMAT_ERROR_NOT_SUPPORTED;
	}
	else if (mali_libformat_is_afrc_modifier(modifier))
	{
		if (format_info.is_afrc == true)
		{
			mali_libformat_extent tile = {};
			auto ret = mali_libformat_get_afrc_paging_tile_dimensions(modifier, &tile.width, &tile.height);
			if (ret != MALI_LIBFORMAT_ERROR_NONE)
			{
				return MALI_LIBFORMAT_ERROR_INVALID;
			}
			mali_libformat_extent clump = {};
			int num_planes = mali_libformat_get_num_planes(fourcc);
			if (num_planes == 0)
			{
				return MALI_LIBFORMAT_ERROR_NOT_SUPPORTED;
			}
			for (int plane = 0; plane < num_planes; ++plane)
			{
				auto compressed_size = mali_libformat_afrc_get_compressed_size(modifier, plane);
				if (compressed_size == -1)
				{
					return MALI_LIBFORMAT_ERROR_INVALID;
				}
				auto size_alignment = mali_libformat_afrc_align_to(compressed_size);
				ret = mali_libformat_get_afrc_clump_dimensions(fourcc, modifier, plane, &clump.width, &clump.height);
				if (ret != MALI_LIBFORMAT_ERROR_NONE)
				{
					return MALI_LIBFORMAT_ERROR_INVALID;
				}
				auto block_extent = tile * clump;
				layout->plane_block_info[layout->num_planes] = {
					block_extent, (uint32_t)compressed_size * static_cast<int>(tile.width * tile.height)
				};
				layout->plane_subsample[layout->num_planes] =
				    mali_libformat_get_subsample_extent_for_plane(fourcc, plane);
				layout->total_size_alignment[layout->num_planes] = size_alignment;
				layout->plane_size_alignment[layout->num_planes++] =
				    MALI_LIBFORMAT_DEFAULT_ALIGNMENT; //not used as part of AFRC
			}
			layout->ip_pixel_align = ip_align_in_pixels;
			layout->tile_size = format_info.tile_size;
			layout->afbc_info.is_afbc = false;
			layout->bits_per_pixel_p0 = format_info.bits_per_pixel[MALI_LIBFORMAT_PLANE0];

			return MALI_LIBFORMAT_ERROR_NONE;
		}

		return MALI_LIBFORMAT_ERROR_NOT_SUPPORTED;
	}
	else if (mali_libformat_is_block_linear_modifier(modifier))
	{
		if (format_info.is_block_linear == true)
		{
			auto block_extent1 = MALI_LIBFORMAT_BLOCK_LINEAR_PIXEL_BLOCK /
			                     mali_libformat_get_subsample_extent_for_plane(fourcc, MALI_LIBFORMAT_PLANE_UV);
			*layout = mali_libformat_linear_semiplanar(
			    ((MALI_LIBFORMAT_PIXEL_NUM_IN_BLOCK_BLOCK_LINEAR * format_info.bits_per_pixel[MALI_LIBFORMAT_PLANE_Y]) /
			     MALI_LIBFORMAT_BITS_IN_BYTE),
			    ((block_extent1.width * block_extent1.height * format_info.bits_per_pixel[MALI_LIBFORMAT_PLANE_UV]) /
			     MALI_LIBFORMAT_BITS_IN_BYTE),
			    MALI_LIBFORMAT_BLOCK_LINEAR_PIXEL_BLOCK, block_extent1, MALI_LIBFORMAT_DEFAULT_ALIGNMENT,
			    mali_libformat_get_subsample_extent_for_plane(fourcc, MALI_LIBFORMAT_PLANE_UV),
			    MALI_LIBFORMAT_BLOCK_LINEAR_PIXEL_BLOCK);

			layout->bits_per_pixel_p0 = format_info.bits_per_pixel[MALI_LIBFORMAT_PLANE0];

			return MALI_LIBFORMAT_ERROR_NONE;
		}

		return MALI_LIBFORMAT_ERROR_NOT_SUPPORTED;
	}
	else
	{
		return MALI_LIBFORMAT_ERROR_NOT_SUPPORTED;
	}
}

mali_libformat_error mali_libformat_compute_allocation(mali_libformat_allocation *allocation,
                                                       const mali_libformat_layout *layout,
                                                       mali_libformat_extent image_extent,
                                                       uint32_t stride_alignment[MALI_LIBFORMAT_MAX_ALLOCATION_PLANES],
						       bool optimize_for_vpu)
{
	int idx;

	if ((allocation == NULL) || (layout == NULL))
	{
		return MALI_LIBFORMAT_ERROR_NO_RESOURCE;
	}
	*allocation = {};
	allocation->num_planes = layout->num_planes;

	for (idx = 0; idx < allocation->num_planes; idx++)
	{
		auto block = layout->plane_block_info[idx];
		/* Align subsample plane based on the format definition*/
		allocation->aligned_extent[idx] = align(
		    (image_extent / layout->plane_subsample[idx]) +
		        mali_libformat_extent{
		            static_cast<uint32_t>((image_extent.width % layout->plane_subsample[idx].width) == 0 ? 0 : 1),
		            static_cast<uint32_t>((image_extent.height % layout->plane_subsample[idx].height) == 0 ? 0 : 1) },
		    block.extent);

		auto [num_blocks_x, num_blocks_y] = allocation->aligned_extent[idx] / block.extent;
		/* Align with VPU firmware for AFBC buffer size calcualation if has vpu usage. */
		if (layout->afbc_info.is_afbc && optimize_for_vpu)
		{
			num_blocks_x = align(allocation->aligned_extent[idx].width, 128) / block.extent.width;
			num_blocks_y = align(allocation->aligned_extent[idx].height, 128) / block.extent.height;
		}

		uint32_t block_stride = num_blocks_x * block.size;
		allocation->planes[idx].block_stride = block_stride;
		allocation->planes[idx].average_row_stride =
		    align(block_stride * layout->tile_size / block.extent.height, stride_alignment[idx]) / layout->tile_size;
		uint64_t plane_size =
		    static_cast<uint64_t>(allocation->planes[idx].average_row_stride) * num_blocks_y * block.extent.height;
		if (layout->afbc_info.is_afbc)
		{
			/* In AFBC there's an 128 bytes alignment for each superblock that affects the values
			   of both the average byte stride and the plane size while in fact we don't want this
			   alignment to be affecting the average byte stride. */
			allocation->planes[idx].average_row_stride =
			    layout->afbc_info.bpp[idx / 2] * allocation->aligned_extent[idx].width / MALI_LIBFORMAT_BITS_IN_BYTE;
		}
		/* Align plane to ip requirement (e.g. CPU) */
		allocation->aligned_extent[idx] = align(allocation->aligned_extent[idx], layout->ip_pixel_align);

		allocation->total_size = align(allocation->total_size, layout->total_size_alignment[idx]);
		plane_size = align(plane_size, layout->plane_size_alignment[idx]);
		/* Set the offset of the current plane */
		auto plane_offset = allocation->total_size;
		allocation->planes[idx].offset = plane_offset;
		/* Set the current plane size after alignment */
		allocation->planes[idx].size = plane_size;
		/* Update the total size */
		allocation->total_size += plane_size;
	}

	allocation->pixel_stride =
	    (allocation->planes[MALI_LIBFORMAT_PLANE0].average_row_stride * MALI_LIBFORMAT_BITS_IN_BYTE) /
	    layout->bits_per_pixel_p0;

	/**
	 * Merge the AFBC header and body into single allocation plane:
	 * The offest should be taken from the offset calculated in header allocation plane.
	 * The size should be the sum of both header and body sizes which were calculated above.
	 * All other fields (aligned_extent, block_stride, average_row_stride) should be taken
	 * from the body allocation plane.
	 * The number of planes should be divided by 2.
	 * The total size of the allocation is the same.
	 **/
	if (layout->afbc_info.is_afbc)
	{
		for (int idx_out = 0; idx_out < allocation->num_planes; idx_out++)
		{
			if (idx_out < allocation->num_planes / 2)
			{
				/* Adjust the 1st half of the allocation planes to hold the calculated data */
				int idx_in = idx_out * 2;
				allocation->aligned_extent[idx_out] = allocation->aligned_extent[idx_in + 1];
				allocation->planes[idx_out].offset = allocation->planes[idx_in].offset;
				allocation->planes[idx_out].block_stride = allocation->planes[idx_in + 1].block_stride;
				allocation->planes[idx_out].average_row_stride = allocation->planes[idx_in + 1].average_row_stride;
				allocation->planes[idx_out].size =
				    allocation->planes[idx_in].size + allocation->planes[idx_in + 1].size;
			}
			else
			{
				/* Initialize the rest of the planes data to 0 */
				allocation->aligned_extent[idx_out] = { 0, 0 };
				allocation->planes[idx_out].offset = 0;
				allocation->planes[idx_out].block_stride = 0;
				allocation->planes[idx_out].average_row_stride = 0;
				allocation->planes[idx_out].size = 0;
			}
		}
		allocation->num_planes /= 2;

		/*
		 * We only check the first plane as it will be bigger or equal in size with the rest of
		 * the planes.
		 */
		if (allocation->planes[0].size > layout->afbc_info.plane_limit)
		{
			return MALI_LIBFORMAT_ERROR_NOT_SUPPORTED;
		}
	}

	return MALI_LIBFORMAT_ERROR_NONE;
}
