/*
 * Copyright (C) 2016-2024 ARM Limited. All rights reserved.
 *
 * Copyright (C) 2008 The Android Open Source Project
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

#include <inttypes.h>
#include <assert.h>
#include <atomic>
#include <algorithm>
#include <unordered_map>
#include <hardware/hardware.h>
#include <hardware/gralloc1.h>

#include "buffer_allocation.h"
#include "allocator/allocator.h"
#include "allocator/shared_memory/shared_memory.h"
#include "buffer.h"
#include "buffer_descriptor.h"
#include "log.h"
#include "format_info.h"
#include "format_selection.h"
#include "usages.h"
#include "helper_functions.h"

#include "mali_libformat.h"
#include "drm_utils.h"
#include "libformat/mali_fourcc.h"

/*
 * Get a global unique ID
 */
static uint64_t getUniqueId()
{
	static std::atomic<uint32_t> counter(0);
	uint64_t id = static_cast<uint64_t>(getpid()) << 32;
	return id | counter++;
}

static uint32_t afrc_plane_alignment_requirement(uint32_t coding_unit_size)
{
	switch (coding_unit_size)
	{
	case 16:
		return 1024;
	case 24:
		return 512;
	case 32:
		return 2048;
	default:
		MALI_GRALLOC_LOGE("internal error: invalid coding unit size (%" PRIu32 ")", coding_unit_size);
		return 0;
	}
}

std::optional<alloc_type_t> get_alloc_type(const internal_format_t format, const uint64_t usage)
{
	const format_info_t *format_info = format.get_base_info();
	if (format_info == nullptr)
	{
		return std::nullopt;
	}

	alloc_type_t alloc_type{};
	alloc_type.primary_type = AllocBaseType::UNCOMPRESSED;
	alloc_type.is_multi_plane = format_info->npln > 1;
	alloc_type.is_tiled = false;
	alloc_type.is_padded = false;
	alloc_type.is_frontbuffer_safe = false;

	/* Determine AFBC type for this format. This is used to decide alignment.
	   Split block does not affect alignment, and therefore doesn't affect the allocation type. */
	if (format.is_afbc())
	{
		/* YUV transform shall not be enabled for a YUV format */
		if (format_info->is_yuv && format.get_afbc_yuv_transform())
		{
			MALI_GRALLOC_LOG(WARNING) << std::showbase
			                          << "YUV Transform is incorrectly enabled for format = " << std::hex
			                          << format_info->id << ". Extended internal format = " << format;
		}

		/* Determine primary AFBC (superblock) type. */
		alloc_type.primary_type = AllocBaseType::AFBC;
		if (format.get_afbc_32x8())
		{
			alloc_type.primary_type = AllocBaseType::AFBC_WIDEBLK;
		}
		else if (format.get_afbc_64x4())
		{
			alloc_type.primary_type = AllocBaseType::AFBC_EXTRAWIDEBLK;
		}

		if (format.get_afbc_double_body())
		{
			alloc_type.is_frontbuffer_safe = true;
		}

		if (format.get_afbc_tiled_headers())
		{
			alloc_type.is_tiled = true;

			if (format_info->npln > 1 && !format.get_afbc_64x4() && format_info->is_yuv)
			{
				MALI_GRALLOC_LOGW("Extra-wide AFBC must be signalled for multi-plane formats. "
				                  "Falling back to single plane AFBC.");
				alloc_type.is_multi_plane = false;
			}
		}
		else
		{
			if (format_info->is_yuv && format_info->npln > 1)
			{
				MALI_GRALLOC_LOGW("Multi-plane AFBC for YUV is not supported without tiling. "
				                  "Falling back to single plane AFBC.");
				alloc_type.is_multi_plane = false;
			}
		}

		if (format.get_afbc_64x4() && !alloc_type.is_tiled)
		{
			/* Headers must be tiled for extra-wide. */
			MALI_GRALLOC_LOGE("ERROR: Invalid to specify extra-wide block without tiled headers.");
			return std::nullopt;
		}

		if (alloc_type.is_frontbuffer_safe && (format.get_afbc_32x8() || format.get_afbc_64x4()))
		{
			MALI_GRALLOC_LOGE("ERROR: Front-buffer safe not supported with wide/extra-wide block.");
		}

		if (format_info->npln == 1 && format.get_afbc_32x8() && format.get_afbc_64x4())
		{
			/* "Wide + Extra-wide" implicitly means "multi-plane". */
			MALI_GRALLOC_LOGE("ERROR: Invalid to specify multiplane AFBC with single plane format.");
			return std::nullopt;
		}

		if (usage & MALI_GRALLOC_USAGE_AFBC_PADDING)
		{
			alloc_type.is_padded = true;
		}
	}
	else if (format.is_afrc())
	{
		alloc_type.primary_type = AllocBaseType::AFRC;

		if (format.get_afrc_rot_layout())
		{
			alloc_type.afrc.paging_tile_width = 8;
			alloc_type.afrc.paging_tile_height = 8;
		}
		else
		{
			alloc_type.afrc.paging_tile_width = 16;
			alloc_type.afrc.paging_tile_height = 4;
		}

		alloc_type.afrc.rgba_luma_coding_unit_bytes = to_bytes(format.get_afrc_rgba_coding_size());
		alloc_type.afrc.rgba_luma_plane_alignment =
		    afrc_plane_alignment_requirement(alloc_type.afrc.rgba_luma_coding_unit_bytes);
		if (alloc_type.afrc.rgba_luma_plane_alignment == 0)
		{
			return std::nullopt;
		}

		alloc_type.afrc.chroma_coding_unit_bytes = to_bytes(format.get_afrc_chroma_coding_size());
		alloc_type.afrc.chroma_plane_alignment =
		    afrc_plane_alignment_requirement(alloc_type.afrc.chroma_coding_unit_bytes);
		if (alloc_type.afrc.chroma_plane_alignment == 0)
		{
			return std::nullopt;
		}

		for (auto plane = 0; plane < format_info->npln; ++plane)
		{
			switch (format_info->ncmp[plane])
			{
			case 1:
				alloc_type.afrc.clump_width[plane] = alloc_type.afrc.paging_tile_width;
				alloc_type.afrc.clump_height[plane] = alloc_type.afrc.paging_tile_height;
				break;
			case 2:
				alloc_type.afrc.clump_width[plane] = 8;
				alloc_type.afrc.clump_height[plane] = 4;
				break;
			case 3:
			case 4:
				alloc_type.afrc.clump_width[plane] = 4;
				alloc_type.afrc.clump_height[plane] = 4;
				break;
			default:
				MALI_GRALLOC_LOGE("internal error: invalid number of components in plane %d (%d)",
				                  static_cast<int>(plane), static_cast<int>(format_info->ncmp[plane]));
				return std::nullopt;
			}
		}
	}
	else if (format.is_block_linear())
	{
		alloc_type.primary_type = AllocBaseType::BLOCK_LINEAR;
	}
	return alloc_type;
}

/*
 * Validate selected format against requested.
 * Return true if valid, false otherwise.
 */
static bool validate_format(const format_info_t *const format, const alloc_type_t alloc_type,
                            const buffer_descriptor_t *const bufDescriptor)
{
	if (alloc_type.is_afbc())
	{
		/*
		 * Validate format is supported by AFBC specification and gralloc.
		 */
		if (format->afbc == false)
		{
			MALI_GRALLOC_LOGE("ERROR: AFBC selected but not supported for base format: %s",
			                  internal_format_to_string(format->id).c_str());
			return false;
		}

		/*
		 * Enforce consistency between number of format planes and
		 * request for single/multi-plane AFBC.
		 */
		if (((format->npln == 1 && alloc_type.is_multi_plane) || (format->npln > 1 && !alloc_type.is_multi_plane)))
		{
			MALI_GRALLOC_LOGE("ERROR: Format (%s, num planes: %u) is incompatible with %s-plane AFBC request",
			                  internal_format_to_string(format->id).c_str(), format->npln,
			                  (alloc_type.is_multi_plane) ? "multi" : "single");
			return false;
		}
		/* Enforce consistency between AFBC allocation type and plane count.
		 */
		else if ((format->npln == 1 && (alloc_type.primary_type == AllocBaseType::AFBC_EXTRAWIDEBLK)))
		{
			MALI_GRALLOC_LOGE("ERROR: Format (%s, num planes: %u) is incompatible with AFBC request type: %d",
			                  internal_format_to_string(format->id).c_str(), format->npln, alloc_type.primary_type);
			return false;
		}
	}
	else if (alloc_type.is_afrc())
	{
		if (!format->afrc)
		{
			MALI_GRALLOC_LOGE("ERROR: AFRC format requested but not supported for base format: %s",
			                  internal_format_to_string(format->id).c_str());
			return false;
		}
	}
	else if (alloc_type.is_block_linear())
	{
		if (!format->block_linear)
		{
			MALI_GRALLOC_LOGE("ERROR: Block Linear format requested but not supported for base format: %s",
			                  internal_format_to_string(format->id).c_str());
			return false;
		}
	}
	else
	{
		if (format->linear == false)
		{
			MALI_GRALLOC_LOGE("ERROR: Uncompressed format requested but not supported for base format: %s",
			                  internal_format_to_string(format->id).c_str());
			return false;
		}
	}

	if (format->id == MALI_GRALLOC_FORMAT_INTERNAL_BLOB && bufDescriptor->height != 1)
	{
		MALI_GRALLOC_LOGE("ERROR: Height for format BLOB must be 1.");
		return false;
	}

	return true;
}

static void from_libformat_layout_to_plane_layout(plane_layout &planes_lo,
                                                  mali_libformat_allocation &libformat_allocation)
{
	for (size_t i = 0; i < planes_lo.size(); ++i)
	{
		planes_lo[i].offset = libformat_allocation.planes[i].offset;
		planes_lo[i].byte_stride = libformat_allocation.planes[i].average_row_stride;
		planes_lo[i].alloc_width = libformat_allocation.aligned_extent[i].width;
		planes_lo[i].alloc_height = libformat_allocation.aligned_extent[i].height;
	}
}

/**
 * @brief Updates the stride_alignment of YV12 format due to its constraints:
 * Since the stride alignment must satisfy both CPU and HW
 * constraints, the luma stride must be doubled.
 * YV12 stride has additional complexity since chroma stride
 * must conform to the following:
 * chroma_stride = ALIGN(luma stride/2, 16).
 *
 * @param plane            Plane index.
 * @param stride_alignment Stride alignment array to be updated.
 */
static void mali_gralloc_update_yv12_stride(int8_t plane,
                                            uint32_t stride_alignment[MALI_LIBFORMAT_MAX_ALLOCATION_PLANES])
{
	if (plane == MALI_LIBFORMAT_PLANE_Y)
	{
		/*
		 * Multiply the luma stride by 2 so that the chroma stride can satisfy
		 * both CPU and HW alignment (chroma stride should be half the size
		 * of the luma stride).
		 */
		stride_alignment[MALI_LIBFORMAT_PLANE_Y] *= 2;
	}
	else
	{
		/*
		 * Derive chroma stride from luma and align to 16.
		 */
		stride_alignment[plane] = GRALLOC_ALIGN(stride_alignment[MALI_LIBFORMAT_PLANE_Y] / 2, 16);
	}
}

static void mali_gralloc_update_descriptor(buffer_descriptor_t *descriptor, mali_libformat_allocation *allocation,
                                           uint64_t usage)
{
	descriptor->size = allocation->total_size;

	if (usage & (GRALLOC_USAGE_SW_READ_MASK | GRALLOC_USAGE_SW_WRITE_MASK))
	{
		descriptor->pixel_stride = allocation->pixel_stride;
	}
	else
	{
		descriptor->pixel_stride = 0;
	}

	if (descriptor->layer_count > 1)
	{
		descriptor->size *= descriptor->layer_count;
	}
	from_libformat_layout_to_plane_layout(descriptor->plane_info, *allocation);
}

static uint32_t mali_gralloc_find_compatible_format(uint32_t gralloc_internal_format)
{
	static const std::unordered_map<mali_gralloc_internal_format, uint32_t> format_mapping_table = {
		{ MALI_GRALLOC_FORMAT_INTERNAL_RAW10, ARM_PRIV_DRM_FORMAT_RAW10 },
		{ MALI_GRALLOC_FORMAT_INTERNAL_RAW12, ARM_PRIV_DRM_FORMAT_RAW12 },
		{ MALI_GRALLOC_FORMAT_INTERNAL_BLOB, DRM_FORMAT_R8 },
		{ MALI_GRALLOC_FORMAT_INTERNAL_STENCIL_8, DRM_FORMAT_R8 },
		{ MALI_GRALLOC_FORMAT_INTERNAL_DEPTH_24, DRM_FORMAT_RGB888 },
		{ MALI_GRALLOC_FORMAT_INTERNAL_DEPTH_32F_STENCIL_8, ARM_PRIV_DRM_FORMAT_40BPP },
		{ MALI_GRALLOC_FORMAT_INTERNAL_DEPTH_32F, DRM_FORMAT_RGBA8888 },
		{ MALI_GRALLOC_FORMAT_INTERNAL_DEPTH_24_STENCIL_8, DRM_FORMAT_RGBA8888 },
		{ MALI_GRALLOC_FORMAT_INTERNAL_DEPTH_16, DRM_FORMAT_RGB888_A8 },
		{ MALI_GRALLOC_FORMAT_INTERNAL_Y8, ARM_PRIV_DRM_FORMAT_Y8 },
		{ MALI_GRALLOC_FORMAT_INTERNAL_Y16, ARM_PRIV_DRM_FORMAT_Y16 },
	};

	auto entry = format_mapping_table.find(gralloc_internal_format);
	if (entry == format_mapping_table.end())
	{
		return DRM_FORMAT_INVALID;
	}

	return entry->second;
}

static int mali_gralloc_get_drm_params(buffer_descriptor_t *descriptor, uint32_t *drm_format_fourcc,
                                       uint64_t *drm_format_modifier, const format_info_t *format_info)
{
	private_handle_t hnd(descriptor->size, descriptor->consumer_usage, descriptor->producer_usage, -1,
	                     descriptor->hal_format, descriptor->alloc_format, descriptor->width, descriptor->height, 0,
	                     descriptor->plane_info, descriptor->pixel_stride, (format_info->npln > 1 ? true : false));
	*drm_format_modifier = drm_modifier_from_handle(&hnd);

	/* Try to map internal format to official DRM format using Gralloc's table first */
	*drm_format_fourcc = drm_fourcc_from_handle(&hnd);
	if (DRM_FORMAT_INVALID != *drm_format_fourcc)
	{
		return 0;
	}

	/* Try to map internal format to local DRM format */
	*drm_format_fourcc = mali_gralloc_find_compatible_format(format_info->id);
	if (DRM_FORMAT_INVALID != *drm_format_fourcc)
	{
		return 0;
	}

	/* Gralloc couldn't map the internal format to a DRM format - return error */
	return -EINVAL;
}

int mali_gralloc_derive_format_and_size(buffer_descriptor_t *descriptor)
{

	int alloc_width = descriptor->width;
	int alloc_height = descriptor->height;
	uint64_t usage = descriptor->producer_usage | descriptor->consumer_usage;
	/*
	 * Select optimal internal pixel format based upon
	 * usage and requested format.
	 */
	descriptor->alloc_format = mali_gralloc_select_format(*descriptor, usage);
	if (descriptor->alloc_format.is_undefined())
	{
		MALI_GRALLOC_LOGE("ERROR: Unrecognized and/or unsupported format %s and usage %s",
		                  internal_format_to_string(descriptor->hal_format).c_str(),
		                  gralloc_usage_to_string(usage).c_str());
		return -EINVAL;
	}

	const auto *format_info = descriptor->alloc_format.get_base_info();
	if (format_info == nullptr)
	{
		return -EINVAL;
	}

	/*
	 * Obtain allocation type (uncompressed, AFBC basic, etc...)
	 */
	auto alloc_type = get_alloc_type(descriptor->alloc_format, usage);
	if (!alloc_type.has_value())
	{
		return -EINVAL;
	}

	if (!validate_format(format_info, *alloc_type, descriptor))
	{
		return -EINVAL;
	}

	/*
	 * Resolution of frame (allocation width and height) might require adjustment.
	 * This adjustment is only based upon specific usage and pixel format.
	 * If using AFBC, further adjustments to the allocation width and height will be made later
	 * based on AFBC alignment requirements and, for YUV, the plane properties.
	 */
	mali_gralloc_adjust_dimensions(descriptor->alloc_format, usage, &alloc_width, &alloc_height);

	mali_libformat_allocation allocation;
	mali_libformat_layout layout;
	uint32_t drm_format_fourcc;
	uint64_t drm_format_modifier;
	auto error = mali_gralloc_get_drm_params(descriptor, &drm_format_fourcc, &drm_format_modifier, format_info);
	if (error != 0)
	{
		MALI_GRALLOC_LOGE("Could not find DRM format");
		return -EINVAL;
	}
	bool has_cpu_usage = usage & (GRALLOC_USAGE_SW_READ_MASK | GRALLOC_USAGE_SW_WRITE_MASK);
	bool has_gpu_usage = usage & ~(GRALLOC_USAGE_PRIVATE_MASK | GRALLOC_USAGE_SW_READ_MASK |
	                               GRALLOC_USAGE_SW_WRITE_MASK | GRALLOC_USAGE_FRONTBUFFER);
	bool has_vpu_usage = usage & (GRALLOC_USAGE_DECODER | GRALLOC_USAGE_HW_VIDEO_ENCODER);
	uint32_t stride_alignment[MALI_LIBFORMAT_MAX_ALLOCATION_PLANES];

	/* Currently the CPU is the only IP that requires different alignment - has_cpu_usage is used for that. */
	mali_libformat_extent ip_align_extent = { static_cast<uint32_t>(has_cpu_usage ? format_info->align_w_cpu : 1), 1 };
	error = mali_libformat_get_layout(&layout, drm_format_fourcc, drm_format_modifier, ip_align_extent,
	                                  alloc_type->is_padded);
	if (error != MALI_LIBFORMAT_ERROR_NONE)
	{
		MALI_GRALLOC_LOGE("Failed to get Libformat layout");
		return -EINVAL;
	}

	error = mali_libformat_get_mali_stride_alignment(drm_format_fourcc, drm_format_modifier, stride_alignment,
	                                                 has_gpu_usage, has_cpu_usage ? format_info->align_w_cpu : 0);
	if (error != MALI_LIBFORMAT_ERROR_NONE)
	{
		MALI_GRALLOC_LOGE("Failed to get Libformat stride alignment");
		return -EINVAL;
	}

	if (format_info->id == MALI_GRALLOC_FORMAT_INTERNAL_YV12 && has_gpu_usage && has_cpu_usage)
	{
		/*
		 * Update YV12 stride with both CPU & HW usage due to constraint of chroma stride.
		 */
		for (int plane = 0; plane < MALI_LIBFORMAT_MAX_PLANES; plane++)
		{
			mali_gralloc_update_yv12_stride(plane, stride_alignment);
		}
	}

	mali_libformat_extent image_extent = { static_cast<uint32_t>(alloc_width), static_cast<uint32_t>(alloc_height) };
	error = mali_libformat_compute_allocation(&allocation, &layout, image_extent, stride_alignment, has_vpu_usage);
	if (error != MALI_LIBFORMAT_ERROR_NONE)
	{
		return -EINVAL;
	}
	mali_gralloc_update_descriptor(descriptor, &allocation, usage);
	return 0;
}

unique_private_handle mali_gralloc_buffer_allocate(buffer_descriptor_t *descriptor)
{
	int err = mali_gralloc_derive_format_and_size(descriptor);
	if (err != 0)
	{
		return nullptr;
	}
	auto handle = allocator_allocate(descriptor);
	if (handle == nullptr)
	{
		MALI_GRALLOC_LOGE("Buffer allocation failed: %s", strerror(ENOMEM));
		return nullptr;
	}

	handle->backing_store_id = getUniqueId();

	return handle;
}
