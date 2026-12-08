/*
 * Copyright (C) 2021-2024 Arm Limited. All rights reserved.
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

/**
 * @file
 * Contains the implementation to get file descriptors for
 * reference Gralloc for the DRM Hardware Composer
 */

#define LOG_TAG "hwc-bufferinfo-mappermetadata-arm"

#include <bufferinfo/BufferInfoMapperMetadata.h>

#include <algorithm>
#include <aidl/arm/graphics/ArmMetadataType.h>
#include <gralloctypes/Gralloc4.h>
#include <inttypes.h>
#include <limits.h>
#include <log/log.h>
#include <ui/GraphicBufferMapper.h>
#include <vector>

#if PLATFORM_API_LEVEL <= 34
#include <android/hardware/graphics/mapper/4.0/IMapper.h>

using android::hardware::hidl_vec;
using android::hardware::graphics::mapper::V4_0::Error;
using android::hardware::graphics::mapper::V4_0::IMapper;
#endif /* PLATFORM_API_LEVEL <= 34 */

#if PLATFORM_API_LEVEL >= 34
#include <android/hardware/graphics/mapper/IMapper.h>
#include <aidl/android/hardware/graphics/allocator/IAllocator.h>
#include <dlfcn.h>
#include <android/binder_manager.h>

using aidl::android::hardware::graphics::allocator::IAllocator;
#endif /* PLATFORM_API_LEVEL >= 34 */

namespace android
{

static status_t DecodePlaneFds(const uint8_t *input, size_t input_size, std::vector<int64_t> *fds);

#define GRALLOC_ARM_METADATA_TYPE_NAME "arm.graphics.ArmMetadataType"
#if PLATFORM_API_LEVEL <= 34
const IMapper::MetadataType arm_plane_fds_metadata_type = {
	GRALLOC_ARM_METADATA_TYPE_NAME, static_cast<int64_t>(aidl::arm::graphics::ArmMetadataType::PLANE_FDS)
};
#endif /* PLATFORM_API_LEVEL <= 34 */

#if PLATFORM_API_LEVEL >= 34
const std::string aidl_allocator_service_name = std::string{ IAllocator::descriptor } + "/default";

const AIMapper_MetadataType arm_plane_fds_metadata_type_stable_c = {
	GRALLOC_ARM_METADATA_TYPE_NAME, static_cast<int64_t>(aidl::arm::graphics::ArmMetadataType::PLANE_FDS)
};

std::shared_ptr<IAllocator> GetAidlAllocator(int min_version)
{
	auto allocator =
	    IAllocator::fromBinder(ndk::SpAIBinder(AServiceManager_checkService(aidl_allocator_service_name.c_str())));

	int32_t version = 0;
	if (allocator != nullptr && allocator->getInterfaceVersion(&version).isOk())
	{
		if (version >= min_version)
		{
			return allocator;
		}
	}

	return nullptr;
}

static AIMapper *GetStableCMapperService()
{
	const int min_version_required = 2;
	/* AIDL allocator 2 supports the calls we require for C IMapper */
	auto allocator = GetAidlAllocator(min_version_required);
	if (allocator == nullptr)
	{
		/* No AIDL allocator V2 loaded */
		return nullptr;
	}

	std::string mapper_suffix;
	auto status = allocator->getIMapperLibrarySuffix(&mapper_suffix);
	if (!status.isOk())
	{
		ALOGE("Failed to get IMapper library suffix");
		return nullptr;
	}

	std::string lib_dir_name = "lib";
#if defined(__LP64__) || defined(_LP64)
	lib_dir_name += "64";
#endif

	std::string lib_name = "/vendor/" + lib_dir_name + "/hw/mapper." + mapper_suffix + ".so";
	void *mapper_library = dlopen(lib_name.c_str(), RTLD_LOCAL | RTLD_NOW);
	if (mapper_library == nullptr)
	{
		ALOGE("Failed to locate stable-C mapper library");
		return nullptr;
	}

	typedef AIMapper_Error (*AIMapper_loadIMapperFn)(AIMapper * _Nullable * _Nonnull outImplementation);
	auto mapper_loader = reinterpret_cast<AIMapper_loadIMapperFn>(dlsym(mapper_library, "AIMapper_loadIMapper"));
	if (mapper_loader == nullptr)
	{
		ALOGE("Failed to locate stable-C mapper library load function");
		return nullptr;
	}

	AIMapper *mapper = nullptr;
	auto result = mapper_loader(&mapper);
	if (result != AIMAPPER_ERROR_NONE)
	{
		ALOGE("Failed to call stable-C mapper library function with error: %d", static_cast<int>(result));
		return nullptr;
	}

	return mapper;
}

static std::optional<status_t> GetAndDecodeBufferMetadataStableC(buffer_handle_t buffer_handle,
                                                                 std::vector<int64_t> *fds)
{
	static AIMapper *mapper;
	static std::once_flag flag;

	std::call_once(flag, []() { mapper = GetStableCMapperService(); });

	if (mapper == nullptr)
	{
		return std::nullopt;
	}

	std::vector<uint8_t> tmp_output(512); /* Pre-allocate some memory for the query */
	int32_t size_required = mapper->v5.getMetadata(buffer_handle, arm_plane_fds_metadata_type_stable_c,
	                                               tmp_output.data(), tmp_output.capacity());
	if (size_required < 0)
	{
		ALOGE("Gralloc metadata error %d", size_required);
		return android::BAD_VALUE;
	}
	else if (size_required > static_cast<int32_t>(tmp_output.capacity()))
	{
		tmp_output.resize(size_required);
		size_required = mapper->v5.getMetadata(buffer_handle, arm_plane_fds_metadata_type_stable_c, tmp_output.data(),
		                                       tmp_output.capacity());
	}

	if (size_required < 0)
	{
		ALOGE("Gralloc metadata error %d", size_required);
		return android::BAD_VALUE;
	}

	tmp_output.resize(size_required);

	return android::DecodePlaneFds(tmp_output.data(), tmp_output.size(), fds);
}

#endif /* PLATFORM_API_LEVEL >= 34 */

static status_t DecodePlaneFds(const uint8_t *input, size_t input_size, std::vector<int64_t> *fds)
{
	int64_t size = 0;

	if (input_size < sizeof(int64_t))
	{
		ALOGE("Bad input size %zu", input_size);
		return android::BAD_VALUE;
	}

	memcpy(&size, input, sizeof(int64_t));
	if (size < 0)
	{
		ALOGE("Bad fds size decoded %" PRId64, size);
		return android::BAD_VALUE;
	}

	auto fds_size = size * sizeof(int64_t);
	if (input_size - sizeof(int64_t) < fds_size)
	{
		ALOGE("Bad input size %d to expected %" PRId64, static_cast<int>(input_size - sizeof(int64_t)), fds_size);
		return android::BAD_VALUE;
	}

	const uint8_t *fds_start = input + sizeof(int64_t);

	fds->resize(size);
	memcpy(fds->data(), fds_start, fds_size);

	return android::OK;
}

#if PLATFORM_API_LEVEL <= 34
static std::optional<status_t> GetAndDecodeBufferMetadataHidl(buffer_handle_t buffer_handle, std::vector<int64_t> *fds)
{
	static android::sp<IMapper> mapper;
	static std::once_flag flag;

	std::call_once(flag, []() { mapper = IMapper::getService(); });

	if (mapper == nullptr)
	{
		return std::nullopt;
	}

	android::status_t result = android::BAD_VALUE;
	const void *handle = reinterpret_cast<const void *>(buffer_handle);
	mapper->get(const_cast<void *>(handle), arm_plane_fds_metadata_type,
	            [&result, &fds](Error error, const hidl_vec<uint8_t> &metadata) {
		            switch (error)
		            {
		            case Error::NONE:
			            break;
		            case Error::UNSUPPORTED:
			            ALOGE("Gralloc implementation does not support the metadata needed "
			                  "to access the plane fds");
			            result = android::BAD_VALUE;
			            return;
		            default:
			            ALOGE("Gralloc metadata error %d", error);
			            result = android::BAD_VALUE;
			            return;
		            }
		            result = android::DecodePlaneFds(metadata.data(), metadata.size(), fds);
	            });
	return result;
}
#endif /* PLATFORM_API_LEVEL <= 34 */

#if defined(USE_LEGACY_DRM_HWC) && USE_LEGACY_DRM_HWC == 0
int BufferInfoMapperMetadata::GetFds(buffer_handle_t buffer_handle, BufferInfo *bo)
#else
int BufferInfoMapperMetadata::GetFds(buffer_handle_t buffer_handle, hwc_drm_bo_t *bo)
#endif
{
	std::optional<status_t> result{ std::nullopt };
	std::vector<int64_t> fds;

#if PLATFORM_API_LEVEL >= 34
	result = GetAndDecodeBufferMetadataStableC(buffer_handle, &fds);
#endif /* PLATFORM_API_LEVEL >= 34 */

#if PLATFORM_API_LEVEL <= 34
	if (!result.has_value())
	{
		result = GetAndDecodeBufferMetadataHidl(buffer_handle, &fds);
	}
#endif /* PLATFORM_API_LEVEL <= 34 */

	assert(result.has_value());

	if (result.value() != android::OK)
	{
		return result.value();
	}
	else if (fds.empty())
	{
		return android::BAD_VALUE;
	}

	for (int i = 0; i < fds.size(); i++)
	{
		/* Check for valid fd and also that it doesn't overflow when casted */
		if (fds[i] <= 0 || fds[i] > UINT_MAX)
		{
			ALOGE("Encountered invalid fd %" PRId64, fds[i]);
			return android::BAD_VALUE;
		}

		bo->prime_fds[i] = static_cast<uint32_t>(fds[i]);
	}

	return result.value();
}

} /* end namespace android */
