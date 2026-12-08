/*
 * Copyright (C) 2019-2024 Arm Limited.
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

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#include "mali_drm_fourcc.h"
#include <stdint.h>

/* FOURCCs for formats that do not currently exist upstream, but should.
 *
 * Formats defined in this file MUST have at least one user via the winsys interface. For formats only used internally
 * (e.g formats only used for PBuffers or YUV intermediate formats), the cobj_surface_format interface should be used
 * directly.
 *
 * Formats defined here _should_ be in the process of being upstreamed.
 *
 * Temporary FOURCCs have the pattern [A][r][m][0-9A-Za-z].
 * The corresponding macros must have the form ARM_DRM_FORMAT_xxx
 * The following temporary FOURCCs have already been used:
 *     Arm0: ARM_DRM_FORMAT_NV15
 *     Arm1: ARM_DRM_FORMAT_Q410
 *     Arm2: ARM_DRM_FORMAT_Q401
 *     Arm3: ARM_DRM_FORMAT_AXBXGXRX106106106106
 *     ARM5: ARM_PRIV_DRM_FORMAT_AYUV2101010
 *     ARM6: ARM_PRIV_DRM_FORMAT_YUYV10101010
 *     ARM7: ARM_PRIV_DRM_FORMAT_VYUY10101010
 *     ARM9: ARM_PRIV_DRM_FORMAT_Y_UV422_10BIT
 *     ArmA: ARM_PRIV_DRM_FORMAT_40BPP
 *     ArmB: ARM_PRIV_DRM_FORMAT_RAW10
 *     ArmC: ARM_PRIV_DRM_FORMAT_RAW12
 *     ArmD: ARM_PRIV_DRM_FORMAT_Y8
 *     ArmE: ARM_PRIV_DRM_FORMAT_Y16
 *     ArmF: ARM_DRM_FORMAT_R10X6
 *     ArmG: ARM_DRM_FORMAT_R10X6G10X6
 *     ArmH: ARM_DRM_FORMAT_R10X6G10X6B10X6A10X6
 *     ArmI: ARM_DRM_FORMAT_R12X4
 *     ArmJ: ARM_DRM_FORMAT_R12X4G12X4
 *     ArmK: ARM_DRM_FORMAT_R12X4G12X4B12X4A12X4
 *     ArmL: ARM_DRM_FORMAT_R14X2
 *     ArmM: ARM_DRM_FORMAT_R14X2G14X2
 *     ArmN: ARM_DRM_FORMAT_R14X2G14X2B14X2A14X2
 *
 * Once upstreamed the ARM_DRM_FORMAT_xxxx definition below should be removed.
 * These temporary FOURCCs should not be re-used. For example, Arm0 should only be used for
 * ARM_DRM_FORMAT_NV15 and must not be used for a different format, even after ARM_DRM_FORMAT_NV15
 * is upstreamed and its definition is removed from this file.
 *
 * WARNING: Both the macro name and the FOURCC value are very likely to change when these formats are upstreamed. As
 * such, there is *no* API or ABI stability guarantee for formats defined in this file.
 */

#ifndef ARM_DRM_FORMAT_R10X6
#define ARM_DRM_FORMAT_R10X6 fourcc_code('A', 'r', 'm', 'F')
#endif

#ifndef ARM_DRM_FORMAT_R10X6G10X6
#define ARM_DRM_FORMAT_R10X6G10X6 fourcc_code('A', 'r', 'm', 'G')
#endif

#ifndef ARM_DRM_FORMAT_R10X6G10X6B10X6A10X6
#define ARM_DRM_FORMAT_R10X6G10X6B10X6A10X6 fourcc_code('A', 'r', 'm', 'H')
#endif

#ifndef ARM_DRM_FORMAT_R12X4
#define ARM_DRM_FORMAT_R12X4 fourcc_code('A', 'r', 'm', 'I')
#endif

#ifndef ARM_DRM_FORMAT_R12X4G12X4
#define ARM_DRM_FORMAT_R12X4G12X4 fourcc_code('A', 'r', 'm', 'J')
#endif

#ifndef ARM_DRM_FORMAT_R12X4G12X4B12X4A12X4
#define ARM_DRM_FORMAT_R12X4G12X4B12X4A12X4 fourcc_code('A', 'r', 'm', 'K')
#endif

#ifndef ARM_DRM_FORMAT_R14X2
#define ARM_DRM_FORMAT_R14X2 fourcc_code('A', 'r', 'm', 'L')
#endif

#ifndef ARM_DRM_FORMAT_R14X2G14X2
#define ARM_DRM_FORMAT_R14X2G14X2 fourcc_code('A', 'r', 'm', 'M')
#endif

#ifndef ARM_DRM_FORMAT_R14X2G14X2B14X2A14X2
#define ARM_DRM_FORMAT_R14X2G14X2B14X2A14X2 fourcc_code('A', 'r', 'm', 'N')
#endif

/* FOURCCs for formats that do not exist upstream and will not be upstreamed, and used internally by libformat and
 * Gralloc. */

/* A dummy format to represent 40 bits per pixel formats */
#ifndef ARM_PRIV_DRM_FORMAT_40BPP
#define ARM_PRIV_DRM_FORMAT_40BPP fourcc_code('A', 'r', 'm', 'A')
#endif

#ifndef ARM_PRIV_DRM_FORMAT_RAW10
#define ARM_PRIV_DRM_FORMAT_RAW10 fourcc_code('A', 'r', 'm', 'B')
#endif

#ifndef ARM_PRIV_DRM_FORMAT_RAW12
#define ARM_PRIV_DRM_FORMAT_RAW12 fourcc_code('A', 'r', 'm', 'C')
#endif

#ifndef ARM_PRIV_DRM_FORMAT_Y8
#define ARM_PRIV_DRM_FORMAT_Y8 fourcc_code('A', 'r', 'm', 'D')
#endif

#ifndef ARM_PRIV_DRM_FORMAT_Y16
#define ARM_PRIV_DRM_FORMAT_Y16 fourcc_code('A', 'r', 'm', 'E')
#endif

/* DRM FOURCC modifiers that do not currently exist upstream, but should.
 *
 * Format modifiers defined here _should_ be in the process of being upstreamed.
 *
 * WARNING: Both the macro name and the FOURCC modifier value are very likely
 * to change when these format modifiers are upstreamed. As such, there is *no*
 * API or ABI stability guarantee for format modifiers defined in this file.
 */

#ifndef DRM_FORMAT_P212
#define DRM_FORMAT_P212 fourcc_code('P', '2', '1', '2')
#endif

#ifndef DRM_FORMAT_P214
#define DRM_FORMAT_P214 fourcc_code('P', '2', '1', '4')
#endif

#ifndef DRM_FORMAT_P014
#define DRM_FORMAT_P014 fourcc_code('P', '0', '1', '4')
#endif

/* Below here are utilities to aid use of the drm_fourcc values - there is no intention to
 * upstream these */
#define fourcc_mod_code_get_vendor(val) ((val) >> 56)
#define fourcc_mod_code_get_type(val) (((val) >> 52) & DRM_FORMAT_MOD_ARM_TYPE_MASK)

#ifdef __cplusplus
}
#endif /* __cplusplus */
