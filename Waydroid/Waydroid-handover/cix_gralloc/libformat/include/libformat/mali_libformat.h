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

#pragma once

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <errno.h>

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* Maximum number of planes in a format */
#define MALI_LIBFORMAT_MAX_PLANES 3

/* Maximum number of planes in a libformat allocation layout.
 * This is not the same as MALI_LIBFORMAT_MAX_PLANES because of
 * the AFBC cases where the header and the body are in seperate planes.
 */
#define MALI_LIBFORMAT_MAX_ALLOCATION_PLANES 6

/* Definition of planes */
#define MALI_LIBFORMAT_PLANE0 0
#define MALI_LIBFORMAT_PLANE1 1
#define MALI_LIBFORMAT_PLANE2 2
#define MALI_LIBFORMAT_PLANE_Y MALI_LIBFORMAT_PLANE0
#define MALI_LIBFORMAT_PLANE_UV MALI_LIBFORMAT_PLANE1

/* Round 'x' to next closest multiple of 'alignment' where 'alignment' is a power of 2 */
#define MALI_LIBFORMAT_ALIGN(x, alignment) (((x) + ((alignment)-1)) & ~((alignment)-1))

typedef enum mali_libformat_error
{
	MALI_LIBFORMAT_ERROR_NONE = 0,
	MALI_LIBFORMAT_ERROR_INVALID = -EINVAL,
	MALI_LIBFORMAT_ERROR_NOT_SUPPORTED = -ENOTSUP,
	MALI_LIBFORMAT_ERROR_NO_RESOURCE = -ENOMEM,
} mali_libformat_error;

typedef struct mali_libformat_extent
{
	uint32_t width;
	uint32_t height;
} mali_libformat_extent;

typedef struct mali_libformat_afbc_factors
{
	uint32_t width;
	uint32_t height;
} mali_libformat_afbc_factors;

typedef struct mali_libformat_afbc_info
{
	bool is_afbc;
	uint32_t bpp[MALI_LIBFORMAT_MAX_PLANES];
	uint64_t plane_limit;
} mali_libformat_afbc_info;

typedef struct mali_libformat_layout_block
{
	struct mali_libformat_extent extent;
	uint32_t size;
} mali_libformat_layout_block;

typedef struct mali_libformat_layout
{
	size_t num_planes;
	mali_libformat_layout_block
	    plane_block_info[MALI_LIBFORMAT_MAX_ALLOCATION_PLANES]; // Describes the block info per plane
	mali_libformat_extent ip_pixel_align; // defines extra alignement for different ips
	/* This alignment is required when the buffer is allocated with AFRC. The total size is */
	/* aligned after each plane. In non AFRC cases the value should be 1 and not affect the */
	/* caluclations. */
	uint32_t total_size_alignment[MALI_LIBFORMAT_MAX_ALLOCATION_PLANES];
	/* This alignment is required when the buffer is allocated with AFBC */
	/* Each plane or its header are aligned if required. In non AFBC cases */
	/* the value should be 1 and not affect the caluclations. */
	uint32_t plane_size_alignment[MALI_LIBFORMAT_MAX_ALLOCATION_PLANES];
	struct mali_libformat_extent plane_subsample[MALI_LIBFORMAT_MAX_ALLOCATION_PLANES];
	uint32_t tile_size;
	mali_libformat_afbc_info afbc_info;
	uint32_t bits_per_pixel_p0;
} mali_libformat_layout;

typedef struct mali_libformat_allocation_plane
{
	uint64_t offset;
	uint64_t size;
	int block_stride;
	uint32_t average_row_stride;
} mali_libformat_allocation_plane;

typedef struct mali_libformat_allocation
{
	mali_libformat_extent aligned_extent[MALI_LIBFORMAT_MAX_ALLOCATION_PLANES]; // Plane alignment
	uint64_t total_size;
	size_t num_planes;
	mali_libformat_allocation_plane planes[MALI_LIBFORMAT_MAX_ALLOCATION_PLANES];
	uint32_t pixel_stride;
} mali_libformat_allocation;

typedef struct mali_libformat_format_info
{
	uint32_t num_of_planes;
	uint32_t bits_per_pixel[MALI_LIBFORMAT_MAX_PLANES];
	uint32_t bits_per_pixel_afbc[MALI_LIBFORMAT_MAX_PLANES];
	uint32_t yuv_subsampling;
	uint32_t tile_size;
	uint32_t num_of_components[MALI_LIBFORMAT_MAX_PLANES];
	struct mali_libformat_layout_block layout_block_info[MALI_LIBFORMAT_MAX_ALLOCATION_PLANES];
	bool is_linear;
	bool is_block_linear;
	bool is_afbc;
	bool is_afrc;
} mali_libformat_format_info;

/**
 * @brief Get the format info struct.
 * Get the format's data struct (mali_libformat_format_info).
 *
 * @param fourcc [in]  FOURCC value of the format.
 * @param info   [out] The format's data information.
 *
 * @return mali_libformat_error - enum error value code.
 */
mali_libformat_error mali_libformat_get_format_info(uint32_t fourcc, struct mali_libformat_format_info *info);

/**
 * @brief Updates the GPU preferred stride alignment array for a giving DRM fourcc format and modifier.
 *
 * @param fourcc                   [in]  FOURCC value of the format.
 * @param modifier                 [in]  Modifier value.
 * @param stride_alignment         [out] The stride alignment array to update.
 * @param optimize_for_mali        [in]  True to optimize the stride alignemt for Mali GPU, false otherwise.
 * @param optimize_for_pixel_width [in]  Size to optimize the stride alignment for, zero to ignore.
 *
 * @return 0 for success, otherwise error value.
 */
mali_libformat_error mali_libformat_get_mali_stride_alignment(
    uint32_t fourcc, uint64_t modifier, uint32_t stride_alignment[MALI_LIBFORMAT_MAX_ALLOCATION_PLANES],
    bool optimize_for_mali, uint32_t optimize_for_pixel_width);

/**
 * @brief Fills the 'mali_libformat_layout' structure with the correct values for each plane
 *        according to the given DRM fourcc format, modifier and the requested alignment for
 *        the block width and returns the error (status).
 *
 * @param layout                 [out]  mali_libformat_layout structure to fill.
 * @param fourcc                 [in]   DRM fourcc format value.
 * @param modifier               [in]   DRM fourcc Modifier value.
 * @param ip_align_in_pixels     [in]   ip alignment for image extent [in pixels].
 * @param is_afbc_padded         [in]   AFBC padding.
 *
 * @return MALI_LIBFORMAT_ERROR_NONE on success, MALI_LIBFORMAT_ERROR_INVALID on failure.
 */
mali_libformat_error mali_libformat_get_layout(mali_libformat_layout *layout, uint32_t fourcc, uint64_t modifier,
                                               mali_libformat_extent ip_align_in_pixels, bool is_afbc_padded);

/**
 * @brief Computes the total size in bytes needed to allocate for a given layout
 *        over a given image dimensions and returns the error (status).
 *
 * @param allocation       [out]    mali_libformat_allocation structure to fill.
 * @param layout           [in]     mali_libformat_layout structure (which should be filled by mali_libformat_get_layout API).
 * @param image_extent     [in]     The image extent requested for allocation.
 * @param stride_alignment [in]     Array of byte stride alignments per plane [in Bytes].
 * @param optimize_for_vpu [in]     True to optimize the plane size for Linlon VPU, false otherwise.
 *
 * @return MALI_LIBFORMAT_ERROR_NONE on success, MALI_LIBFORMAT_ERROR_INVALID on failure.
 */
mali_libformat_error mali_libformat_compute_allocation(mali_libformat_allocation *allocation,
                                                       const mali_libformat_layout *layout,
                                                       mali_libformat_extent image_extent,
                                                       uint32_t stride_alignment[MALI_LIBFORMAT_MAX_ALLOCATION_PLANES],
						       bool optimize_for_vpu = false);

/**
 * @brief Returns the number of planes for the given format.
 *
 * @param format [in] FOURCC value of the format.
 *
 * @return Number of planes for the given format.
 */
int mali_libformat_get_num_planes(uint32_t format);

/**
 * @brief Outputs the number of bits per pixel array for the given format.
 *
 * @param format [in]  FOURCC value of the format.
 * @param bpp    [out] Output array to hold the bits per pixel.
 *
 * @return MALI_LIBFORMAT_ERROR_NONE for success, MALI_LIBFORMAT_ERROR_INVALID if the format is not on the DRM data base.
 */
mali_libformat_error mali_libformat_get_bits_per_pixel(uint32_t format, uint32_t bpp[MALI_LIBFORMAT_MAX_PLANES]);

/**
 * @brief Outputs the number of bits per pixel afbc array for the given format.
 *
 * @param format   [in]  FOURCC value of the format.
 * @param bpp_afbc [out] Output array to hold the bits per pixel afbc.
 *
 * @return MALI_LIBFORMAT_ERROR_NONE for success, MALI_LIBFORMAT_ERROR_INVALID if the format is not on the DRM data base.
 */
mali_libformat_error mali_libformat_get_bits_per_pixel_afbc(uint32_t format,
                                                            uint32_t bpp_afbc[MALI_LIBFORMAT_MAX_PLANES]);

/**
 * @brief Returns the name in string for the given format.
 *
 * @param format [in] FOURCC value of the format.
 *
 * @return string for the given format.
 */
const char *mali_libformat_to_string(uint32_t format);

/**
 * @brief Returns indication if the format is yuv
 *
 * @param format [in] FOURCC value of the format.
 *
 * @return True if the given format is yuv.
 */
bool mali_libformat_is_yuv(uint32_t format);

/**
 * @brief Returns the yuv subsampling value for the given format.
 *
 * @param format [in] FOURCC value of the format.
 *
 * @return the yuv subsampling value for the given format.
 */
int mali_libformat_get_yuv_subsampling(uint32_t format);

/**
 * @brief send as output parameter the number of components for the given plane for AFRC.
 *
 * @param fourcc            [in]  FOURCC value of the format.
 * @param plane             [in]  Format's plane index.
 * @param num_of_components [out] Number of components for the given plane.
 *
 * @return  MALI_LIBFORMAT_ERROR_NONE on success, MALI_LIBFORMAT_ERROR_INVALID on failure.
 */
mali_libformat_error mali_libformat_get_components_per_plane(uint32_t fourcc, int plane, int *num_of_components);

#ifdef __cplusplus
} //extern "C"
#endif /* __cplusplus */
