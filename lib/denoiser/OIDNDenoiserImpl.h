// Copyright 2023-2024 DreamWorks Animation LLC
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "DenoiserImpl.h"

#include <OpenImageDenoise/oidn.h>
#include <string>
#include <vector>

namespace moonray {
namespace denoiser {

class OIDNDenoiserImpl : public DenoiserImpl
{
public:
    OIDNDenoiserImpl(OIDNDeviceType deviceType,
                     int width,
                     int height,
                     bool useAlbedo,
                     bool useNormals,
                     std::string* errorMsg);
    ~OIDNDenoiserImpl();

    void denoise(const float *inputBeauty,  // RGBA
                 const float *inputAlbedo,  // RGBA
                 const float *inputNormals, // RGBA
                 float *output,       // RGBA
                 std::string* errorMsg) override;

private:
    void denoiseInDeviceMemory(const float *inputBeauty, const float *inputAlbedo, const float *inputNormals,
                               float *output, std::string* errorMsg);

    OIDNDeviceType mDeviceType;
    // Whether the buffers are in the GPU's own memory, as RGBA, rather than in memory shared with the CPU, as RGB.
    bool mDeviceMemory = false;
    OIDNDevice mDevice = nullptr;
    OIDNFilter mFilter = nullptr;
    OIDNBuffer mInputBeauty3 = nullptr;
    OIDNBuffer mInputAlbedo3 = nullptr;
    OIDNBuffer mInputNormals3 = nullptr;
    OIDNBuffer mOutput3 = nullptr;
};

} // namespace denoiser
} // namespace moonray

