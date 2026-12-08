# Mali GPUs Gralloc Module User Guide

## Build time configuration

The project is designed to support multiple Android releases and HAL interface
versions. Consequently, a configuration step is required before invoking make
to build the project. The standard workflow is to setup the AOSP build
environment as usual and run `configure` with no arguments. The script will
determine which build files to enable based on the environment.

```sh
source build/envsetup.sh
lunch <target>
vendor/arm/wsialloc/configure
```

## Runtime configuration

This Gralloc implementation chooses an optimal image format based on the system
hardware capabilities. These capabilities are expressed in XML and read at
runtime. All configuration files with the .xml file extension are iterated and
read from the `/vendor/etc/gralloc` directory.

### XML file format

#### Version 0.1

Not supported by this version of Gralloc.

#### Version 0.2-0.5

See `interfaces/capabilities/capabilities_type.xsd` for the XML schema
definition.

### Changelog

**Version 0.5**
* Added AFBC_LINEAR_DOUBLE_BODY capability to define double body layout, without tiled headers(linear)

**Version 0.4**

* Added AFBC_FORMAT_Y210 capability to define if the device supports Y210 format with AFBC
* Added FORMAT_DEPTH_STENCIL capability to define if the device supports depth / stencil formats

**Version 0.3**

* Added FORMAT_RGB16 capability to define if the device supports 16 bit raw, uncompressed and AFBC data formats
* Added FORMAT_R10G10B10A10 capability to define if the device supports RGBA_10101010 format

**Version 0.2**

* Changed XML schema to support specifying multiple IPs in a single XML file
* The IPs no longer are described based on the filename but has been moved inside
  the XML schema.

### Description

The `<capabilities>` element is the root of the XML document. It must have a
`version` attribute with a supported schema version listed above and a valid `<ip_capabilities>` attribute/s.

The `<ip_capabilities>` attribute describes the a set of capabilities for an IP.
The `<ip_capabilities>` has an `ip` field which specifies the actual IP for
which the capabilities are described. The following values can be specified
for the `ip` field:

| IP        |
| :-------- |
| `GPU`     |
| `DPU`     |
| `DPU_AEU` |
| `VPU`     |
| `CAM`     |

**It is important to note that these values are case sensitive and must be in
all uppercase characters.**

The table below lists the way Gralloc will interpret the relevant usages for specific
`ip` attributes used.

| IP    | Relevant usages          | Interpretation |
| :---- | :----------------------- | :------------- |
| `GPU` | `GPU_RENDER_TARGET`      | Write          |
|       | `GPU_TEXTURE`            | Read           |
|       | `GPU_DATA_BUFFER`        | Read           |
| `DPU` | `COMPOSER_CLIENT_TARGET` | Write          |
|       | `COMPOSER_OVERLAY`       | Read           |
| `VPU` | `VIDEO_ENCODER`          | Read           |
|       | `VIDEO_DECODER`          | Write          |
| `CAM` | `CAMERA_OUTPUT`          | Write          |
|       | `CAMERA_INPUT`           | Read           |

Within the `<ip_capabilities>` element are zero or more `<feature>` elements.
These elements specify what Gralloc features/formats are supported by the IP
block. Each `<feature>` element must have a `name` attribute. Listed below are
all the accepted feature names and their descriptions. In addition to the
`name` attribute, a `permission` attribute specifies whether the feature is
available for read or write access.

**Permissions**

| Permission | Description             |
| :--------- | :---------------------- |
| `RW`       | Read and write possible |
| `RO`       | Read only               |
| `WO`       | Write only              |
| `NO`       | No capability (default) |

**Additional uncompressed formats**

| Feature                     | Description                                            |
| :-------------------------- | :----------------------------------------------------- |
| `FORMAT_R10G10B10A2`        | `RGBA_1010102` format                                  |
| `FORMAT_R10G10B10A10`       | `RGBA_10101010` format                                 |
| `FORMAT_R16G16B16A16_FLOAT` | `RGBA_FP16` format                                     |
| `FORMAT_RGB16`              | R16/RG16 formats (uncompressed and AFBC)               |
| `YUV_BL_8`                  | 8-bit 16x16 block-linear formats (not CPU accessible)  |
| `YUV_BL_10`                 | 10-bit 16x16 block-linear formats (not CPU accessible) |

**Depth / Stencil Formats**

| Feature                | Description                       |
| :--------------------- | :-------------------------------- |
| `FORMAT_DEPTH_STENCIL` | Depth / stencil formats supported |

The above capability currently covers the following depth / stencil formats:
* HAL_PIXEL_FORMAT_DEPTH_16
* HAL_PIXEL_FORMAT_DEPTH_24_STENCIL_8
* HAL_PIXEL_FORMAT_DEPTH_32F

**Arm Framebuffer Compression ('AFBC') features**

| Feature                          | Description                                              |
| :------------------------------- | :------------------------------------------------------- |
| `AFBC_16X16`                     | 16x16 'basic' block size (required for all AFBC modes)   |
| `AFBC_32X8`                      | 32x8 'wide' block size                                   |
| `AFBC_64X4`                      | 64x4 'extra-wide' block size (multi-plane)               |
| `AFBC_BLOCK_SPLIT`               | Block split feature (applicable to 16x16 and 32x8 modes) |
| `AFBC_TILED_HEADERS`             | Tiled header layout                                      |
| `AFBC_DOUBLE_BODY`               | Double body layout (useful for single buffer surfaces)   |
| `AFBC_LINEAR_DOUBLE_BODY`        | Double body layout without TILED_HEADERS(linear)         |
| `AFBC_WRITE_NON_SPARSE`          | Producer requires sparse layout                          |
| `AFBC_YUV`                       | Permits AFBC with YUV formats                            |
| `AFBC_FORMAT_R16G16B16A16_FLOAT` | Permits AFBC with `RGBA_FP16` format                     |
| `AFBC_FORMAT_Y210`               | Permits AFBC with `Y210` format                          |

If AFBC_DOUBLE_BODY is utilized without AFBC_TILED_HEADERS or AFBC_LINEAR_DOUBLE_BODY,
the configuration of capabilities remains incomplete, potentially leading to
unexpected behavior.

**Compressed format support**

When using the Arm reference Gralloc to allocate AFBC compatible buffers,
some specific formats must comply with some rules according to the Android version.
The table below illustrates the necessary formats + usage combinations needed for formats
on different Android versions:

| Desired format     | Android version | Requested format + usage combinaton needed                |
| :----------------- | :-------------- | :-------------------------------------------------------- |
| `AFBC R16G16_UINT` | 13              | `HAL_PIXEL_FORMAT_IMPLEMENTATION_DEFINED` + camera usages |
| `AFBC R16G16_UINT` | 14              | `PIXEL_FORMAT_R16G16_UINT`                                |
| `AFBC R16_UINT`    | 13              | `HAL_PIXEL_FORMAT_RAW16`                                  |
| `AFBC R16_UINT`    | 14              | `PIXEL_FORMAT_R16_UINT`                                   |

Camera usages are defined as at least one of the following buffer usages:

| Buffer usage         |
| :--------------------|
| `CAMERA_OUTPUT`      |
| `CAMERA_INPUT`       |
| `SENSOR_DIRECT_DATA` |

**Arm Fixed Rate Compression ('AFRC') features**

| Feature            | Description                    |
| :------------------| :----------------------------- |
| `AFRC_ROT_LAYOUT`  | Inline rotation capable layout |
| `AFRC_SCAN_LAYOUT` | Scanline optimized layout      |

#### Example

/vendor/etc/gralloc/capabilities.xml
```xml
<capabilities version="0.5">
  <ip_capabilities ip="GPU">
    <feature name="FORMAT_R10G10B10A2" permission="RW" />
    <feature name="FORMAT_R16G16B16A16_FLOAT" permission="RW" />
    <feature name="AFBC_LINEAR_DOUBLE_BODY" permission="RW" />
    <feature name="AFBC_16X16" permission="RW" />
    <feature name="AFBC_32X8" permission="RW" />
    <feature name="AFBC_YUV" permission="RW" />
    <feature name="AFBC_BLOCK_SPLIT" permission="RW" />
    <feature name="FORMAT_RGB16" permission="RW" />
    <feature name="YUV_BL_8" permission="RO" />
  </ip_capabilities>

  <ip_capabilities ip="DPU">
    <feature name="FORMAT_R10G10B10A2" permission="RO" />
    <feature name="FORMAT_R16G16B16A16_FLOAT" permission="RO" />
    <feature name="AFBC_16X16" permission="RO" />
    <feature name="AFBC_YUV" permission="RO" />
    <feature name="YUV_BL_8" permission="RO" />
  </ip_capabilities>
</capabilities>
```

#### Notes

* CPU capabilities are fixed and not customizable.
* All features are opt-in; they are assumed to be unsupported if unspecified in
  the configuration.
* Having multiple specifications of capabilities (i.e. multiple
  `<ip_capabilities>` nodes with the same `ip` attribute) in the
  configuration files should be considered invalid usage and
  will cause undefined behavior.

## Functionally Tested Mapper Metadata

This Gralloc implementation supports setting and getting of all the
`StandardMetadataType` types defined in [AOSP](https://cs.android.com/android/platform/superproject/+/master:hardware/interfaces/graphics/common/aidl/android/hardware/graphics/common/StandardMetadataType.aidl).
This support is tested through the Allocator and Mapper VTS tests.

Not all of the supported buffer metadata are tested when this Gralloc implementation
is used with the Mali GPU drivers. The following is a list of metadata types which
are used and tested:
- `USAGE`
- `PLANE_LAYOUTS`
- `PIXEL_FORMAT_FOURCC`
- `PIXEL_FORMAT_MODIFIER`
- `CROP`
- `WIDTH`
- `HEIGHT`
- `ALLOCATION_SIZE`
- `LAYER_COUNT`
- `DATASPACE`
- `CHROMA_SITING`
