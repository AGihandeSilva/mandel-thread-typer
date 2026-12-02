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


};
#endif

#include "ComputeTaskGenerator.cpp"

#endif // COMPUTETASK_H
