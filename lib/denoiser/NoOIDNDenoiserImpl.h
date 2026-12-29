// Copyright (c) 2026, Gaffer[X] contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "DenoiserImpl.h"

#include <string>

// Stands in for OIDNDenoiserImpl.h in builds without Open Image Denoise. Constructing it always reports an error.

namespace moonray {
namespace denoiser {

enum OIDNDeviceType
{
    OIDN_DEVICE_TYPE_DEFAULT,
    OIDN_DEVICE_TYPE_CPU,
    OIDN_DEVICE_TYPE_CUDA,
    OIDN_DEVICE_TYPE_METAL
};

class OIDNDenoiserImpl : public DenoiserImpl
{
public:
    OIDNDenoiserImpl(OIDNDeviceType, int width, int height, bool useAlbedo, bool useNormals, std::string* errorMsg) :
        DenoiserImpl(width, height, useAlbedo, useNormals)
    {
        *errorMsg = "Open Image Denoise is not supported in this build";
    }

    void denoise(const float*, const float*, const float*, float*, std::string* errorMsg) override
    {
        *errorMsg = "Open Image Denoise is not supported in this build";
    }
};

} // namespace denoiser
} // namespace moonray
