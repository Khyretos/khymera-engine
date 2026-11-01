// This file is part of the FidelityFX SDK.
//
// Copyright (C) 2024 Advanced Micro Devices, Inc.
// 
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files(the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and /or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions :
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

// kke: written for kke after the SDK's other blob accessors (the SDK's own for this effect is
// not vendored); the permutation headers come from tools/fsr3/gen_permutations.py.

#include <FidelityFX/host/ffx_util.h>
#include "ffx_opticalflow_shaderblobs.h"
#include "opticalflow/ffx_opticalflow_private.h"

#include <ffx_opticalflow_prepare_luma_pass_permutations.h>
#include <ffx_opticalflow_prepare_luma_pass_wave64_permutations.h>
#include <ffx_opticalflow_prepare_luma_pass_16bit_permutations.h>
#include <ffx_opticalflow_prepare_luma_pass_wave64_16bit_permutations.h>
#include <ffx_opticalflow_compute_luminance_pyramid_pass_permutations.h>
#include <ffx_opticalflow_compute_luminance_pyramid_pass_wave64_permutations.h>
#include <ffx_opticalflow_compute_luminance_pyramid_pass_16bit_permutations.h>
#include <ffx_opticalflow_compute_luminance_pyramid_pass_wave64_16bit_permutations.h>
#include <ffx_opticalflow_generate_scd_histogram_pass_permutations.h>
#include <ffx_opticalflow_generate_scd_histogram_pass_wave64_permutations.h>
#include <ffx_opticalflow_generate_scd_histogram_pass_16bit_permutations.h>
#include <ffx_opticalflow_generate_scd_histogram_pass_wave64_16bit_permutations.h>
#include <ffx_opticalflow_compute_scd_divergence_pass_permutations.h>
#include <ffx_opticalflow_compute_scd_divergence_pass_wave64_permutations.h>
#include <ffx_opticalflow_compute_scd_divergence_pass_16bit_permutations.h>
#include <ffx_opticalflow_compute_scd_divergence_pass_wave64_16bit_permutations.h>
#include <ffx_opticalflow_compute_optical_flow_advanced_pass_v5_permutations.h>
#include <ffx_opticalflow_compute_optical_flow_advanced_pass_v5_wave64_permutations.h>
#include <ffx_opticalflow_compute_optical_flow_advanced_pass_v5_16bit_permutations.h>
#include <ffx_opticalflow_compute_optical_flow_advanced_pass_v5_wave64_16bit_permutations.h>
#include <ffx_opticalflow_filter_optical_flow_pass_v5_permutations.h>
#include <ffx_opticalflow_filter_optical_flow_pass_v5_wave64_permutations.h>
#include <ffx_opticalflow_filter_optical_flow_pass_v5_16bit_permutations.h>
#include <ffx_opticalflow_filter_optical_flow_pass_v5_wave64_16bit_permutations.h>
#include <ffx_opticalflow_scale_optical_flow_advanced_pass_v5_permutations.h>
#include <ffx_opticalflow_scale_optical_flow_advanced_pass_v5_wave64_permutations.h>
#include <ffx_opticalflow_scale_optical_flow_advanced_pass_v5_16bit_permutations.h>
#include <ffx_opticalflow_scale_optical_flow_advanced_pass_v5_wave64_16bit_permutations.h>

#include <string.h> // for memset

static FfxShaderBlob ffx_opticalflow_prepare_luma_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_opticalflow_prepare_luma_pass_PermutationKey key;
    key.index = 0;
    key.FFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT = 0; // kke interpolates the tone-mapped image
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_prepare_luma_pass_wave64_16bit_PermutationInfo, g_ffx_opticalflow_prepare_luma_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_prepare_luma_pass_wave64_PermutationInfo, g_ffx_opticalflow_prepare_luma_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_prepare_luma_pass_16bit_PermutationInfo, g_ffx_opticalflow_prepare_luma_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_prepare_luma_pass_PermutationInfo, g_ffx_opticalflow_prepare_luma_pass_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_opticalflow_compute_luminance_pyramid_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_opticalflow_compute_luminance_pyramid_pass_PermutationKey key;
    key.index = 0;
    key.FFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT = 0; // kke interpolates the tone-mapped image
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_compute_luminance_pyramid_pass_wave64_16bit_PermutationInfo, g_ffx_opticalflow_compute_luminance_pyramid_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_compute_luminance_pyramid_pass_wave64_PermutationInfo, g_ffx_opticalflow_compute_luminance_pyramid_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_compute_luminance_pyramid_pass_16bit_PermutationInfo, g_ffx_opticalflow_compute_luminance_pyramid_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_compute_luminance_pyramid_pass_PermutationInfo, g_ffx_opticalflow_compute_luminance_pyramid_pass_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_opticalflow_generate_scd_histogram_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_opticalflow_generate_scd_histogram_pass_PermutationKey key;
    key.index = 0;
    key.FFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT = 0; // kke interpolates the tone-mapped image
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_generate_scd_histogram_pass_wave64_16bit_PermutationInfo, g_ffx_opticalflow_generate_scd_histogram_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_generate_scd_histogram_pass_wave64_PermutationInfo, g_ffx_opticalflow_generate_scd_histogram_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_generate_scd_histogram_pass_16bit_PermutationInfo, g_ffx_opticalflow_generate_scd_histogram_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_generate_scd_histogram_pass_PermutationInfo, g_ffx_opticalflow_generate_scd_histogram_pass_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_opticalflow_compute_scd_divergence_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_opticalflow_compute_scd_divergence_pass_PermutationKey key;
    key.index = 0;
    key.FFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT = 0; // kke interpolates the tone-mapped image
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_compute_scd_divergence_pass_wave64_16bit_PermutationInfo, g_ffx_opticalflow_compute_scd_divergence_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_compute_scd_divergence_pass_wave64_PermutationInfo, g_ffx_opticalflow_compute_scd_divergence_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_compute_scd_divergence_pass_16bit_PermutationInfo, g_ffx_opticalflow_compute_scd_divergence_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_compute_scd_divergence_pass_PermutationInfo, g_ffx_opticalflow_compute_scd_divergence_pass_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_opticalflow_compute_optical_flow_advanced_pass_v5Blob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_opticalflow_compute_optical_flow_advanced_pass_v5_PermutationKey key;
    key.index = 0;
    key.FFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT = 0; // kke interpolates the tone-mapped image
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_compute_optical_flow_advanced_pass_v5_wave64_16bit_PermutationInfo, g_ffx_opticalflow_compute_optical_flow_advanced_pass_v5_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_compute_optical_flow_advanced_pass_v5_wave64_PermutationInfo, g_ffx_opticalflow_compute_optical_flow_advanced_pass_v5_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_compute_optical_flow_advanced_pass_v5_16bit_PermutationInfo, g_ffx_opticalflow_compute_optical_flow_advanced_pass_v5_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_compute_optical_flow_advanced_pass_v5_PermutationInfo, g_ffx_opticalflow_compute_optical_flow_advanced_pass_v5_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_opticalflow_filter_optical_flow_pass_v5Blob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_opticalflow_filter_optical_flow_pass_v5_PermutationKey key;
    key.index = 0;
    key.FFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT = 0; // kke interpolates the tone-mapped image
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_filter_optical_flow_pass_v5_wave64_16bit_PermutationInfo, g_ffx_opticalflow_filter_optical_flow_pass_v5_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_filter_optical_flow_pass_v5_wave64_PermutationInfo, g_ffx_opticalflow_filter_optical_flow_pass_v5_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_filter_optical_flow_pass_v5_16bit_PermutationInfo, g_ffx_opticalflow_filter_optical_flow_pass_v5_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_filter_optical_flow_pass_v5_PermutationInfo, g_ffx_opticalflow_filter_optical_flow_pass_v5_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_opticalflow_scale_optical_flow_advanced_pass_v5Blob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_opticalflow_scale_optical_flow_advanced_pass_v5_PermutationKey key;
    key.index = 0;
    key.FFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT = 0; // kke interpolates the tone-mapped image
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_scale_optical_flow_advanced_pass_v5_wave64_16bit_PermutationInfo, g_ffx_opticalflow_scale_optical_flow_advanced_pass_v5_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_scale_optical_flow_advanced_pass_v5_wave64_PermutationInfo, g_ffx_opticalflow_scale_optical_flow_advanced_pass_v5_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_scale_optical_flow_advanced_pass_v5_16bit_PermutationInfo, g_ffx_opticalflow_scale_optical_flow_advanced_pass_v5_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_opticalflow_scale_optical_flow_advanced_pass_v5_PermutationInfo, g_ffx_opticalflow_scale_optical_flow_advanced_pass_v5_IndirectionTable[key.index]);
}

FfxErrorCode opticalflowGetPermutationBlobByIndex(FfxOpticalflowPass passId, uint32_t permutationOptions, FfxShaderBlob* outBlob)
{
    const bool isWave64 = FFX_CONTAINS_FLAG(permutationOptions, OPTICALFLOW_SHADER_PERMUTATION_FORCE_WAVE64);
    const bool is16bit = FFX_CONTAINS_FLAG(permutationOptions, OPTICALFLOW_SHADER_PERMUTATION_ALLOW_FP16);
    switch (passId)
    {
    case FFX_OPTICALFLOW_PASS_PREPARE_LUMA:
    {
        const FfxShaderBlob blob = ffx_opticalflow_prepare_luma_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_OPTICALFLOW_PASS_GENERATE_OPTICAL_FLOW_INPUT_PYRAMID:
    {
        const FfxShaderBlob blob = ffx_opticalflow_compute_luminance_pyramid_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_OPTICALFLOW_PASS_GENERATE_SCD_HISTOGRAM:
    {
        const FfxShaderBlob blob = ffx_opticalflow_generate_scd_histogram_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_OPTICALFLOW_PASS_COMPUTE_SCD_DIVERGENCE:
    {
        const FfxShaderBlob blob = ffx_opticalflow_compute_scd_divergence_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_OPTICALFLOW_PASS_COMPUTE_OPTICAL_FLOW_ADVANCED_V5:
    {
        const FfxShaderBlob blob = ffx_opticalflow_compute_optical_flow_advanced_pass_v5Blob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_OPTICALFLOW_PASS_FILTER_OPTICAL_FLOW_V5:
    {
        const FfxShaderBlob blob = ffx_opticalflow_filter_optical_flow_pass_v5Blob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_OPTICALFLOW_PASS_SCALE_OPTICAL_FLOW_ADVANCED_V5:
    {
        const FfxShaderBlob blob = ffx_opticalflow_scale_optical_flow_advanced_pass_v5Blob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    default:
        FFX_ASSERT_FAIL("Should never reach here.");
        memset(outBlob, 0, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
}

FfxErrorCode opticalflowIsWave64(uint32_t permutationOptions, bool& isWave64)
{
    isWave64 = FFX_CONTAINS_FLAG(permutationOptions, OPTICALFLOW_SHADER_PERMUTATION_FORCE_WAVE64);
    return FFX_OK;
}
