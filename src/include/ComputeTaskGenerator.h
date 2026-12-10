#ifndef COMPUTETASK_H
#define COMPUTETASK_H

#include <functional>
#include "mandelbrotrenderer.h"
#include "computeddatasegment.h"
#include "renderworker.h"

/*
 * This templated class represents
 * the compute kernel task as executed with a given numeric type
 *
 * It works in conjunction with a templated ParameterMaker class
 * which prepares the correct parameter values for the kernel
 * to execute the task given the type used.
 *
 */
template <typename T>
struct ParameterMaker;

#if defined(WIN32) && defined(__AVX2__) || defined(USE_SIMD_AVX2)

namespace MandelBrotRenderer
{
    template<typename T>
    struct AVX2Handler;
}

#endif

namespace MandelBrotRenderer
{
//assemble an AVX2 Handler using the hand-coded attributes given
//to expose the required types and functions to call
#define AVX2_IMPLEMENTATION(FN_SUFFIX, AVX2_TYPE, PARAMETER_TYPE)               \
    using Array = AVX2_TYPE;                                                    \
    AVX2_TYPE Load(const PARAMETER_TYPE* a) const                               \
    {                                                                           \
        return _mm256_load_##FN_SUFFIX(a);                                      \
    }                                                                           \
                                                                                \
    void Store(PARAMETER_TYPE* a, AVX2_TYPE v) const                            \
    {                                                                           \
        return _mm256_store_##FN_SUFFIX(a, v);                                  \
    }                                                                           \
                                                                                \
    AVX2_TYPE Mult(AVX2_TYPE a, AVX2_TYPE b) const                              \
    {                                                                           \
        return _mm256_mul_##FN_SUFFIX(a, b);                                    \
    }                                                                           \
                                                                                \
    AVX2_TYPE Add(AVX2_TYPE a, AVX2_TYPE b) const                               \
    {                                                                           \
        return _mm256_add_##FN_SUFFIX(a, b);                                    \
    }                                                                           \
                                                                                \
    AVX2_TYPE Subtract(AVX2_TYPE a, AVX2_TYPE b) const                          \
    {                                                                           \
        return _mm256_sub_##FN_SUFFIX(a, b);                                    \
    }                                                                           \
                                                                                \
    AVX2_TYPE Set1(PARAMETER_TYPE v) const                                      \
    {                                                                           \
        return _mm256_set1_##FN_SUFFIX(v);                                      \
    }                                                                           \
                                                                                \
    AVX2_TYPE CmpGreaterThan(AVX2_TYPE a, AVX2_TYPE b) const                    \
    {                                                                           \
        return _mm256_cmp_##FN_SUFFIX(a, b, _CMP_GT_OQ);                        \
    }                                                                           \
                                                                                \
    AVX2_TYPE Blend(AVX2_TYPE a, AVX2_TYPE b, AVX2_TYPE c) const                \
    {                                                                           \
        return _mm256_blendv_##FN_SUFFIX(a, b, c);                              \
    }                                                                           \
                                                                                \
    bool AllSet(AVX2_TYPE a, AVX2_TYPE b) const                                 \
    {                                                                           \
        return _mm256_testc_##FN_SUFFIX(a, b);                                  \
    }


template<typename T>
struct AVX2Handler
{
    //intentionally empty for types lacking a AVX2 based compute implementation
};

template<>
struct AVX2Handler<double>
{
    AVX2_IMPLEMENTATION(pd, __m256d, double);

    static constexpr int AVX2_VEC_WIDTH = 4;
};

template<>
struct AVX2Handler<float>
{
    AVX2_IMPLEMENTATION(ps, __m256, float);

    static constexpr int AVX2_VEC_WIDTH = 8;
};
};

template <typename T, int64_t SCALE_SHIFT = 0>
class ComputeTaskGenerator
{
public:
    ComputeTaskGenerator(RenderWorker& workerOwner);

    RenderWorker::computeFunction generateComputeTask();


private:
    RenderWorker& workerOwner;
    uint doMandelbrotCalc(const ParameterMaker<T>& newParams, 
        const T& scaledYOrigin,
        const T& ay,
        const uint MaxIterations,
        int& currentPixelIndex,
        MandelBrotRenderer::ComputeTaskResults& resultData,
        const MandelBrotRenderer::colorMapStore& colormap,
        const T iterationColourScale,
        const bool& abort,
        const MandelBrotRenderer::setType& setToGenerate);
};

#if defined(WIN32) && defined(__AVX2__) || defined(USE_SIMD_AVX2)

template <typename T> requires IsFloatingTypeForAVX2Operations<T>
class ComputeTaskGenerator<T>
{
public:
    ComputeTaskGenerator(RenderWorker& workerOwner);

    RenderWorker::computeFunction generateComputeTask();


private:
    RenderWorker& workerOwner;
    uint doMandelbrotCalc(const ParameterMaker<T>& newParams,
        const T& scaledYOrigin,
        const T& ay,
        const uint MaxIterations,
        int& currentPixelIndex,
        MandelBrotRenderer::ComputeTaskResults& resultData,
        const MandelBrotRenderer::colorMapStore& colormap,
        const T iterationColourScale,
        const bool& abort,
        const MandelBrotRenderer::setType& setToGenerate);

#if defined(WIN32) && defined(__AVX2__) || defined(USE_SIMD_AVX2)
        const MandelBrotRenderer::AVX2Handler<T> m_avx2Handler;
#endif
};
#endif

#include "ComputeTaskGenerator.cpp"

#endif // COMPUTETASK_H
