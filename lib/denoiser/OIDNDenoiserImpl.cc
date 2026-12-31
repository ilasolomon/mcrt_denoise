// Copyright 2023-2024 DreamWorks Animation LLC
// SPDX-License-Identifier: Apache-2.0

#include "OIDNDenoiserImpl.h"

#include <scene_rdl2/common/rec_time/RecTime.h>
#include <scene_rdl2/render/logging/logging.h>

#include <iostream>
#include <string.h>

namespace moonray {
namespace denoiser {

OIDNDenoiserImpl::OIDNDenoiserImpl(OIDNDeviceType deviceType,
                                   int width,
                                   int height,
                                   bool useAlbedo,
                                   bool useNormals,
                                   std::string* errorMsg) :
    DenoiserImpl(width, height, useAlbedo, useNormals)
{
    mDeviceType = deviceType;

    switch (deviceType) {
    case OIDN_DEVICE_TYPE_DEFAULT:
        scene_rdl2::logging::Logger::info("Creating Open Image Denoise denoiser (default/best device)");
        break;
     case OIDN_DEVICE_TYPE_CPU:
        scene_rdl2::logging::Logger::info("Creating Open Image Denoise denoiser (CPU device)");
        break;
    case OIDN_DEVICE_TYPE_CUDA:
        scene_rdl2::logging::Logger::info("Creating Open Image Denoise denoiser (CUDA device)");
        break;
#ifdef PLATFORM_APPLE
    case OIDN_DEVICE_TYPE_METAL:
        scene_rdl2::logging::Logger::info("Creating Open Image Denoise denoiser (METAL device)");
        break;
#endif
    default:
        scene_rdl2::logging::Logger::info("Creating Open Image Denoise denoiser (unknown device)");
    }

    const char* oidnErrorMessage;

    mFilter = nullptr;
    mDevice = oidnNewDevice(deviceType);
    if (!mDevice) {
        if (oidnGetDeviceError(nullptr, &oidnErrorMessage) != OIDN_ERROR_NONE) {
            *errorMsg = oidnErrorMessage;
        } else {
            *errorMsg = "Unable to create OIDN Device";
        }
        return;
    }
    oidnCommitDevice(mDevice);
    if (oidnGetDeviceError(mDevice, &oidnErrorMessage) != OIDN_ERROR_NONE) {
        *errorMsg = oidnErrorMessage;
        return;
    }

    mFilter = oidnNewFilter(mDevice, "RT");
    if (!mFilter) {
        *errorMsg = "Unable to create OIDN Filter";
        return;
    } 
    oidnSetFilter1b(mFilter, "hdr", true);

    // Memory shared by the CPU and a CUDA device moves page by page as each touches it, which on Windows takes far longer
    // than denoising. Copying whole images is fast everywhere.
    mDeviceMemory = oidnGetDeviceInt(mDevice, "type") == OIDN_DEVICE_TYPE_CUDA;
    const size_t pixelSize = (mDeviceMemory ? 4 : 3) * sizeof(float);
    const size_t bufferSize = size_t(mWidth) * mHeight * pixelSize;
    auto newImage = [&](const char* name) {
        OIDNBuffer buffer = mDeviceMemory ? oidnNewBufferWithStorage(mDevice, bufferSize, OIDN_STORAGE_DEVICE)
                                          : oidnNewBuffer(mDevice, bufferSize);
        oidnSetFilterImage(mFilter, name, buffer, OIDN_FORMAT_FLOAT3, mWidth, mHeight, 0, pixelSize, 0);
        return buffer;
    };

    mInputBeauty3 = newImage("color");
    mOutput3 = newImage("output");
    
    if (mUseAlbedo) {
        mInputAlbedo3 = newImage("albedo");
    }

    if (mUseNormals) {
        mInputNormals3 = newImage("normal");
    }
    
    oidnCommitFilter(mFilter);

    if (oidnGetDeviceError(mDevice, &oidnErrorMessage) != OIDN_ERROR_NONE) {
        *errorMsg = oidnErrorMessage;
        return;
    }
}

OIDNDenoiserImpl::~OIDNDenoiserImpl()
{
    switch (mDeviceType) {
    case OIDN_DEVICE_TYPE_DEFAULT:
        scene_rdl2::logging::Logger::info("Freeing Open Image Denoise denoiser (default/best device)");
        break;
     case OIDN_DEVICE_TYPE_CPU:
        scene_rdl2::logging::Logger::info("Freeing Open Image Denoise denoiser (CPU device)");
        break;
    case OIDN_DEVICE_TYPE_CUDA:
        scene_rdl2::logging::Logger::info("Freeing Open Image Denoise denoiser (CUDA device)");
        break;
#ifdef PLATFORM_APPLE
    case OIDN_DEVICE_TYPE_METAL:
        scene_rdl2::logging::Logger::info("Creating Open Image Denoise denoiser (METAL device)");
        break;
#endif
    default:
        scene_rdl2::logging::Logger::info("Freeing Open Image Denoise denoiser (unknown device)");
    }

    if (mInputBeauty3) oidnReleaseBuffer(mInputBeauty3);
    if (mUseAlbedo && mInputAlbedo3) oidnReleaseBuffer(mInputAlbedo3);
    if (mUseNormals && mInputNormals3) oidnReleaseBuffer(mInputNormals3);
    if (mOutput3) oidnReleaseBuffer(mOutput3);

    if (mFilter) oidnReleaseFilter(mFilter);
    if (mDevice) oidnReleaseDevice(mDevice);
}

void 
OIDNDenoiserImpl::denoise(const float *inputBeauty,
                          const float *inputAlbedo,
                          const float *inputNormals,
                          float *output,
                          std::string* errorMsg)
{
    if (mDeviceMemory) {
        denoiseInDeviceMemory(inputBeauty, inputAlbedo, inputNormals, output, errorMsg);
        return;
    }

    float* mInputBeauty3Ptr = (float*)oidnGetBufferData(mInputBeauty3);
    for (int i = 0; i < mWidth * mHeight; i++) {
        mInputBeauty3Ptr[i * 3] = inputBeauty[i * 4];
        mInputBeauty3Ptr[i * 3 + 1] = inputBeauty[i * 4 + 1];
        mInputBeauty3Ptr[i * 3 + 2] = inputBeauty[i * 4 + 2];
    }


    if (mUseAlbedo) {
        float* mInputAlbedo3Ptr = (float*)oidnGetBufferData(mInputAlbedo3);
        for (int i = 0; i < mWidth * mHeight; i++) {
            mInputAlbedo3Ptr[i * 3] = inputAlbedo[i * 4];
            mInputAlbedo3Ptr[i * 3 + 1] = inputAlbedo[i * 4 + 1];
            mInputAlbedo3Ptr[i * 3 + 2] = inputAlbedo[i * 4 + 2];
        }
    }

    if (mUseNormals) {
        float* mInputNormals3Ptr = (float*)oidnGetBufferData(mInputNormals3);
        for (int i = 0; i < mWidth * mHeight; i++) {
            mInputNormals3Ptr[i * 3] = inputNormals[i * 4];
            mInputNormals3Ptr[i * 3 + 1] = inputNormals[i * 4 + 1];
            mInputNormals3Ptr[i * 3 + 2] = inputNormals[i * 4 + 2];
        }
    }

    // scene_rdl2::rec_time::RecTime denoiseTimer;
    // denoiseTimer.start();

    oidnExecuteFilter(mFilter);

    const char* oidnErrorMessage;
    if (oidnGetDeviceError(mDevice, &oidnErrorMessage) != OIDN_ERROR_NONE) {
        *errorMsg = oidnErrorMessage;
        return;
    }

    // std::cerr << "OIDN denoise() elapsed time (s): " << denoiseTimer.end() << std::endl;

    float* mOutput3Ptr = (float*)oidnGetBufferData(mOutput3);
    for (int i = 0; i < mWidth * mHeight; i++) {
        output[i * 4] = mOutput3Ptr[i * 3];
        output[i * 4 + 1] = mOutput3Ptr[i * 3 + 1];
        output[i * 4 + 2] = mOutput3Ptr[i * 3 + 2];
        output[i * 4 + 3] = inputBeauty[i * 4 + 3];
    }
}

void
OIDNDenoiserImpl::denoiseInDeviceMemory(const float *inputBeauty,
                                        const float *inputAlbedo,
                                        const float *inputNormals,
                                        float *output,
                                        std::string* errorMsg)
{
    const size_t numPixels = size_t(mWidth) * mHeight;
    const size_t bufferSize = numPixels * 4 * sizeof(float);
    oidnWriteBuffer(mInputBeauty3, 0, bufferSize, inputBeauty);
    if (mUseAlbedo) oidnWriteBuffer(mInputAlbedo3, 0, bufferSize, inputAlbedo);
    if (mUseNormals) oidnWriteBuffer(mInputNormals3, 0, bufferSize, inputNormals);

    oidnExecuteFilter(mFilter);
    oidnReadBuffer(mOutput3, 0, bufferSize, output);

    const char* oidnErrorMessage;
    if (oidnGetDeviceError(mDevice, &oidnErrorMessage) != OIDN_ERROR_NONE) {
        *errorMsg = oidnErrorMessage;
        return;
    }

    // The filter leaves the fourth channel as it was.
    for (size_t i = 0; i < numPixels; i++) {
        output[i * 4 + 3] = inputBeauty[i * 4 + 3];
    }
}

} // namespace denoiser
} // namespace moonray

