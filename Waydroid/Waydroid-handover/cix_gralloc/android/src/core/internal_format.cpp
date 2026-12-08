/*
 * Copyright (C) 2022-2023 Arm Limited. All rights reserved.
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

#include "internal_format.h"
#include "format_info.h"
#include "usages.h"
#include "format_selection.h"

internal_format_t internal_format_t::from_private(mali_gralloc_android_format private_format)
{
	/* Clean the sentinel bit as it has no purpose after this point. As well clean the data type bit*/
	auto fmt = (static_cast<mali_gralloc_internal_format>(private_format) &
	            ~static_cast<mali_gralloc_internal_format>(MALI_GRALLOC_INTFMT_SENTINEL));

	mali_gralloc_format_data_type data_type;

	switch (mali_gralloc_format_get_base(private_format))
	{
	case MALI_GRALLOC_FORMAT_INTERNAL_STENCIL_8:
	case MALI_GRALLOC_FORMAT_INTERNAL_BLOB:
	case MALI_GRALLOC_FORMAT_INTERNAL_RG16:
	case MALI_GRALLOC_FORMAT_INTERNAL_RAW16:
		/*According to the requirements these formats are considerate as UINT */
		data_type = mali_gralloc_format_data_type::UINT;
		break;
	case MALI_GRALLOC_FORMAT_INTERNAL_RGBA_16161616:
		/* According to the requiremnts HAL_PIXEL_FORMAT_XXX_FP which is mapped to the internal format is
		uncondintionally set to SFLOAT */
		data_type = mali_gralloc_format_data_type::SFLOAT;
		break;
	default:
		/*According to the requirements the default datatype is UNORM */
		data_type = mali_gralloc_format_data_type::UNORM;
		break;
	}

	return internal_format_t(fmt, data_type);
}

mali_gralloc_android_format internal_format_t::get_base() const
{
	return mali_gralloc_format_get_base(m_format);
}

const format_info_t *internal_format_t::get_base_info() const
{
	return get_format_info(get_base());
}

const format_info_t &internal_format_t::base_info() const
{
	auto *ret = get_base_info();
	CHECK(ret != nullptr) << "Attempted access to base info for invalid format";
	return *ret;
}

static std::string format_data_type_to_string(mali_gralloc_format_data_type data_type)
{
	static std::map<mali_gralloc_format_data_type, std::string> table = {
		{ mali_gralloc_format_data_type::UNORM, "UNORM" },   { mali_gralloc_format_data_type::SNORM, "SNORM" },
		{ mali_gralloc_format_data_type::UINT, "UINT" },     { mali_gralloc_format_data_type::SINT, "SINT" },
		{ mali_gralloc_format_data_type::SFLOAT, "SFLOAT" }, { mali_gralloc_format_data_type::UNKNOWN, "UNKNOWN" },
	};

	auto dt_it = table.find(data_type);
	if (dt_it == table.end())
	{
		return "UNKOWN";
	}
	else
	{
		return dt_it->second;
	}
}

std::string internal_format_t::str() const
{
	std::ostringstream out;

	auto format_base = get_base();
	out << std::string(internal_format_to_string(format_base));

	/* Keep track in "done" of the information extracted from format, so we can
	 * check that we have stringified all the information contained in format.
	 */
	auto done = internal_format_t::from_android(format_base, get_format_data_type());

	if (is_afbc())
	{
		out << " + AFBC";
		done.make_afbc();

		if (get_afbc_tiled_headers())
		{
			out << " + TILED";
			done.set_afbc_tiled_headers();
		}

		if (get_afbc_block_split())
		{
			out << " + SPLIT";
			done.set_afbc_block_split();
		}

		if (get_afbc_32x8())
		{
			out << " + WIDE";
			done.set_afbc_32x8();
		}

		if (get_afbc_64x4())
		{
			out << " + EXTRA WIDE";
			done.set_afbc_64x4();
		}

		if (get_afbc_double_body())
		{
			out << " + DOUBLE BODY";
			done.set_afbc_double_body();
		}

		if (get_afbc_yuv_transform())
		{
			out << " + YUV TRANSFORM";
			done.set_afbc_yuv_transform();
		}

		if (get_afbc_sparse())
		{
			out << " + SPARSE";
			done.set_afbc_sparse();
		}

		if (get_afbc_usm())
		{
			out << " + USM";
			done.set_afbc_usm();
		}

		if (get_afbc_bch())
		{
			out << " + BCH";
			done.set_afbc_bch();
		}
	}
	else if (is_afrc())
	{
		done.make_afrc();
		if (get_afrc_rot_layout())
		{
			out << " + AFRC ROT";
			done.set_afrc_rot_layout();
		}
		else
		{
			out << " + AFRC SCAN";
		}

		auto luma_coding_size = get_afrc_luma_coding_size();
		auto chroma_coding_size = get_afrc_chroma_coding_size();
		out << " + " << std::dec << to_bytes(luma_coding_size) << "/" << to_bytes(chroma_coding_size) << " CU SIZE";

		done.set_afrc_luma_coding_size(luma_coding_size);
		done.set_afrc_chroma_coding_size(chroma_coding_size);
	}
	else if (is_block_linear())
	{
		out << " + BLOCK LINEAR";
		done.make_block_linear();
	}

	if (*this != done)
	{
		mali_gralloc_internal_format modifiers = get_modifiers();
		mali_gralloc_internal_format known_modifiers = done.get_modifiers();
		mali_gralloc_internal_format unknown_modifiers = modifiers & ~(known_modifiers);
		out << " + Unknown modifiers: " << std::hex << std::showbase << unknown_modifiers;
	}

	out << " + Datatype: " << format_data_type_to_string(get_format_data_type());
	return out.str();
}
