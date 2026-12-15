#include "ComputeTaskGenerator.h"
#include "ParameterMaker.h"
#include "renderworker.h"
#include <algorithm>

#if defined(WIN32) && defined(__AVX2__) || defined(USE_SIMD_AVX2)
#include <immintrin.h>

template<typename T>
struct AVX2Handler;

#endif


/**********************************************
 *  Compute Task code
 *
 * The bulk of compute time should (hopefully)
 * be spent in code here
 **********************************************/

template<typename T>
concept UsesIntegerRepresentation = std::integral<T>
|| std::same_as<T, MandelBrotRenderer::Int128>
;

template<typename T>
      concept UsesFloatingPointRepresentation = std::floating_point<T>
    || std::same_as<T, MandelBrotRenderer::Float80>
    || std::same_as<T, MandelBrotRenderer::Float128>
    || std::same_as<T, MandelBrotRenderer::Float256>
    || std::same_as<T, MandelBrotRenderer::CustomFloat>
    || std::same_as<T, MandelBrotRenderer::Float20dd>
    || std::same_as<T, MandelBrotRenderer::Float30dd>
    || std::same_as<T, MandelBrotRenderer::Float50dd>
;

template <UsesIntegerRepresentation T, int64_t SCALING_SHIFT>
T normalize(T t) noexcept
{
    return (t >> SCALING_SHIFT);
}

template<UsesIntegerRepresentation T>
bool checkEndCondition(const T& value,
    const T& limit) noexcept {
    return value > limit || value < 0;
}

template<UsesFloatingPointRepresentation T, int64_t >
T normalize(const T t) noexcept { return t; }

template<UsesFloatingPointRepresentation T>
bool checkEndCondition(const T& value, const T& limit) noexcept {
    return value > limit;
}
/*
 * This templated class represents
 * the compute kernel task as executed with a given numeric type
 *
 * It works in conjunction with a templated ParameterMaker class
 * which prepares the correct parameter values for the kernel
 * to execute the task given the type used.
 *
 */

template <typename T, int64_t SCALE_SHIFT>
ComputeTaskGenerator<T, SCALE_SHIFT>::ComputeTaskGenerator(RenderWorker& workerOwner) : workerOwner(workerOwner){}

template <typename T, int64_t SCALE_SHIFT>
RenderWorker::computeFunction ComputeTaskGenerator<T, SCALE_SHIFT>::generateComputeTask()
{
        return ([this] (const ComputedDataSegment& segment, const bool& abort, int& currentPixelIndex, MandelBrotRenderer::ComputeTaskResults& resultData, int y)
                {
#if defined(DEBUG_RAW_DATA)
                    const bool isDebugRow = y == 0;
#endif

                    const uint pass = workerOwner.getPassValue();
                    const uint defaultCalculatedMaxIteration = RenderWorker::calcMaxIterations(pass);
                    const uint userSpecifiedMaxIteration = workerOwner.getIterationUpperLimit();
                    const uint MaxIterations = std::min<uint>(defaultCalculatedMaxIteration, userSpecifiedMaxIteration);

                    const auto limit = static_cast<T>(4);

                    //generate parameters appropriate to the task and chosen numeric type
                    MandelBrotRenderer::Int128 fixedScaling{ 1 };
                    fixedScaling <<= SCALE_SHIFT;
                    const ParameterMaker<T> newParams(segment, limit, fixedScaling);
                    const T scaledYOrigin = newParams.m_originY + (static_cast<T>(y) * newParams.m_scaleFactor);

                    const MandelBrotRenderer::setType setToGenerate =  workerOwner.getSetToGenerate();
                    const T ay = static_cast<T>((setToGenerate == MandelBrotRenderer::setType::mandelbrot) ? scaledYOrigin : newParams.m_originY);

                    const MandelBrotRenderer::colorMapStore& colormap = workerOwner.getColormap();
                    const T iterationColourScale =  static_cast<T>(workerOwner.getIterationColourScale());

                const uint calcIterationsDone = 
                    doMandelbrotCalc(newParams, scaledYOrigin, ay, MaxIterations, currentPixelIndex, resultData, colormap, iterationColourScale, abort, setToGenerate);


                    resultData.m_iterationSum += calcIterationsDone;
        });
}

template <typename T, int64_t SCALE_SHIFT>
uint ComputeTaskGenerator<T, SCALE_SHIFT>::doMandelbrotCalc(const ParameterMaker<T>& newParams, 
                                                            const T& scaledYOrigin,
                                                            const T& ay,
                                                            const uint MaxIterations,
                                                            int& currentPixelIndex,
                                                            MandelBrotRenderer::ComputeTaskResults& resultData,
                                                            const MandelBrotRenderer::colorMapStore& colormap,
                                                            const T iterationColourScale,
                                                            const bool& abort,
                                                            const MandelBrotRenderer::setType& setToGenerate)
{
    uint result = 0;
    for (int x = newParams.m_minX; x < newParams.m_maxX && !abort; ++x) {
        const T ax = (setToGenerate == MandelBrotRenderer::setType::mandelbrot) ? newParams.m_originX + (static_cast<T>(x) * newParams.m_scaleFactor) :
            newParams.m_originX;

        T a1 = (setToGenerate == MandelBrotRenderer::setType::mandelbrot) ? ax : newParams.m_originX + (static_cast<T>(x) * newParams.m_scaleFactor);

        T b1 = static_cast<T>((setToGenerate == MandelBrotRenderer::setType::mandelbrot) ? ay : scaledYOrigin);
        uint numIterations = 0;

        //TODO: consider optimizations of the normalization scheme

        /**************************************
        *
        * mandelbrot (julia) set calculations
        *
        **************************************/
        do {
            if (++numIterations >= MaxIterations)
                break;

            T a2 = (a1 * a1) - (b1 * b1);
            a2 = normalize <T, SCALE_SHIFT >(a2);
            a2 += ax;

            T b2 = (2 * a1 * b1);
            b2 = normalize <T, SCALE_SHIFT >(b2);
            b2 += ay;

            const T mod2Sq = (a2 * a2) + (b2 * b2);
            if (checkEndCondition(mod2Sq, newParams.m_limit))
                break;

            if (++numIterations >= MaxIterations)
                break;
            a1 = (a2 * a2) - (b2 * b2);
            a1 = normalize <T, SCALE_SHIFT >(a1);
            a1 += ax;

            b1 = (2 * a2 * b2);
            b1 = normalize <T, SCALE_SHIFT >(b1);
            b1 += ay;

            const T mod1Sq = (a1 * a1) + (b1 * b1);
            if (checkEndCondition(mod1Sq, newParams.m_limit))
                break;

        } while (true);

        if (numIterations < MaxIterations) {
            (*(resultData.m_rawResultData))[currentPixelIndex] = colormap[static_cast<uint>(static_cast<T>(numIterations) * iterationColourScale)
                % colormap.size()];
        }
#if defined(DEBUG_RAW_DATA)
        //Maintain a raw numIterations result for debug and possible filter use (if filtering is enabled)
        if (isDebugRow)
            (*(resultData.m_rawIterationsData))[x - newParams.m_minX] = numIterations;
#endif      


        ++currentPixelIndex;
        result += numIterations;
    }

    return result;
}

#if defined(WIN32) && defined(__AVX2__) || defined(USE_SIMD_AVX2)

template<typename T> requires IsFloatingTypeForAVX2Operations<T>
ComputeTaskGenerator<T, 0>::ComputeTaskGenerator(RenderWorker& workerOwner) : workerOwner(workerOwner), m_avx2Handler{} {}

template <typename T>  requires IsFloatingTypeForAVX2Operations<T>
RenderWorker::computeFunction ComputeTaskGenerator<T, 0>::generateComputeTask()
{
    return ([this](const ComputedDataSegment& segment, const bool& abort, int& currentPixelIndex, MandelBrotRenderer::ComputeTaskResults& resultData, int y)
    {
#if defined(DEBUG_RAW_DATA)
        const bool isDebugRow = y == 0;
#endif

        const uint pass = workerOwner.getPassValue();
        const uint defaultCalculatedMaxIteration = RenderWorker::calcMaxIterations(pass);
        const uint userSpecifiedMaxIteration = workerOwner.getIterationUpperLimit();
        const uint MaxIterations = std::min<uint>(defaultCalculatedMaxIteration, userSpecifiedMaxIteration);

        constexpr auto limit = static_cast<T>(4);

        //generate parameters appropriate to the task and chosen numeric type
        MandelBrotRenderer::Int128 fixedScaling{ 1 };
        const ParameterMaker<T> newParams(segment, limit, fixedScaling);
        const T scaledYOrigin = newParams.m_originY + (static_cast<T>(y) * newParams.m_scaleFactor);

        const MandelBrotRenderer::setType setToGenerate = workerOwner.getSetToGenerate();
        const T ay = static_cast<T>((setToGenerate == MandelBrotRenderer::setType::mandelbrot) ? scaledYOrigin : newParams.m_originY);

        const MandelBrotRenderer::colorMapStore& colormap = workerOwner.getColormap();
        const T iterationColourScale = static_cast<T>(workerOwner.getIterationColourScale());

        const uint calcIterationsDone =
            doAVXMandelbrotCalc<T>(newParams, scaledYOrigin, ay, MaxIterations, currentPixelIndex, 
                                    resultData, colormap, iterationColourScale, abort, setToGenerate, m_avx2Handler);

        resultData.m_iterationSum += calcIterationsDone;
    });
}

#endif

#if defined(WIN32) && defined(__AVX2__) || defined(USE_SIMD_AVX2)

template <size_t N>
bool AllValuesAreTrue(const bool(&array)[N])
{
    for (const bool i : array)
    {
        if (!i)
        {
            return false;
        }
    }

    return true;
}


template<typename T> requires IsFloatingTypeForAVX2Operations<T>
uint doAVXMandelbrotCalc(
const ParameterMaker<T>& newParams,
    const T& scaledYOrigin,
    const T& ay,
    const uint MaxIterations,
    int& currentPixelIndex,
    MandelBrotRenderer::ComputeTaskResults& resultData,
    const MandelBrotRenderer::colorMapStore& colormap,
    const T iterationColourScale,
    const bool& abort,
    const MandelBrotRenderer::setType& setToGenerate,
    const MandelBrotRenderer::AVX2Handler<T> avx2Handler)
{
    uint result = 0;

    constexpr int numPixels = avx2Handler.AVX2_VEC_WIDTH;
    alignas(32) T ax[numPixels]{};
    alignas(32) T a1[numPixels]{};
    alignas(32) T b1[numPixels]{};
    alignas(32) T a2[numPixels]{};
    alignas(32) T b2[numPixels]{};
    alignas(32) T aSquared[numPixels]{};
    alignas(32) T bSquared[numPixels]{};
    alignas(32) T mod2Sq[numPixels]{};
    alignas(32) T calculatedIterations[numPixels]{};

    uint originalFlags[numPixels]{};

    typename MandelBrotRenderer::AVX2Handler<T>::Array resolvedNow{};
    typename MandelBrotRenderer::AVX2Handler<T>::Array calcIterationValues{};
    typename MandelBrotRenderer::AVX2Handler<T>::Array maskedIterationValues{};
    typename MandelBrotRenderer::AVX2Handler<T>::Array alreadyResolved{};

    typename MandelBrotRenderer::AVX2Handler<T>::Array va;
    typename MandelBrotRenderer::AVX2Handler<T>::Array vb;
    typename MandelBrotRenderer::AVX2Handler<T>::Array vr;

    const typename MandelBrotRenderer::AVX2Handler<T>::Array allSetArray (avx2Handler.Set1(-1));

    for (int x = newParams.m_minX; x < newParams.m_maxX && !abort; x += numPixels) {

        for (int i = 0; i < numPixels; ++i)
        {
            ax[i] = (setToGenerate == MandelBrotRenderer::setType::mandelbrot) ? newParams.m_originX + (static_cast<T>(x + i) * newParams.m_scaleFactor) :
                newParams.m_originX;
            a1[i] = (setToGenerate == MandelBrotRenderer::setType::mandelbrot) ? ax[i] : newParams.m_originX + (static_cast<T>(x + i) * newParams.m_scaleFactor);
            b1[i] = (setToGenerate == MandelBrotRenderer::setType::mandelbrot) ? ay : scaledYOrigin;
        }

        maskedIterationValues = avx2Handler.Set1(0);

        uint numIterations = 0;

        /**************************************
        *
        * mandelbrot (julia) set calculations for either floats or doubles
        * AVX2 (not -512) implementation
        *
        **************************************/

        bool allDone = false;
        do {
            if (allDone || ++numIterations >= MaxIterations)
                break;

            //1) a1 * a1
            va = avx2Handler.Load(a1);
            vr = avx2Handler.Mult(va, va);
            avx2Handler.Store(aSquared, vr);

            //2) b1 * b1
            va = avx2Handler.Load(b1);
            vr = avx2Handler.Mult(va, va);
            avx2Handler.Store(bSquared, vr);
            
            //a1 * a1 - b1 * b1
            va = avx2Handler.Load(aSquared);
            vb = avx2Handler.Load(bSquared);
            vr = avx2Handler.Subtract(va, vb);
            avx2Handler.Store(a2, vr);

            //a2 += ax;
            va = avx2Handler.Load(a2);
            vb = avx2Handler.Load(ax);
            vr = avx2Handler.Add(va, vb);
            avx2Handler.Store(a2, vr);


            //b2 = 2 * a1 * b1;
            va = avx2Handler.Set1(2);
            vb = avx2Handler.Load(a1);
            vr = avx2Handler.Mult(va, vb);
            avx2Handler.Store(b2, vr);
            va = avx2Handler.Load(b2);
            vb = avx2Handler.Load(b1);
            vr = avx2Handler.Mult(va, vb);
            avx2Handler.Store(b2, vr);

            //b2 += ay;
            va = avx2Handler.Set1(ay);
            vb = avx2Handler.Load(b2);
            vr = avx2Handler.Add(va, vb);
            avx2Handler.Store(b2, vr);

            // a2 * a2
            va = avx2Handler.Load(a2);
            vr = avx2Handler.Mult(va, va);
            avx2Handler.Store(aSquared, vr);

            //b2 * b2
            va = avx2Handler.Load(b2);
            vr = avx2Handler.Mult(va,va);
            avx2Handler.Store(bSquared, vr);

            //mod2Sq = (a2 * a2) + (b2 * b2);
            va = avx2Handler.Load(aSquared);
            vb = avx2Handler.Load(bSquared);
            vr = avx2Handler.Add(va, vb);
            avx2Handler.Store(mod2Sq, vr);


            //compare with threshold
            va = avx2Handler.Load(mod2Sq);
            vb = avx2Handler.Set1(newParams.m_limit);
            resolvedNow = avx2Handler.CmpGreaterThan(va, vb);

            //identify pixels which have fulfilled the exit condition
            vb = avx2Handler.Set1(0);
            alreadyResolved = avx2Handler.CmpGreaterThan(maskedIterationValues, vb);

            calcIterationValues = avx2Handler.Set1(numIterations);
            //prepare the required mix of iteration count values from
            //the mix of already resolved pixels and the remaining pixels still running with the current count
            vr = avx2Handler.Blend(calcIterationValues, maskedIterationValues, alreadyResolved);
            va = maskedIterationValues;

            //blend already fixed iteration count values with the current iteration count
            //(for any pixels which have just finished their computation loop now)
            maskedIterationValues = avx2Handler.Blend(va, vr, resolvedNow);

            alreadyResolved = avx2Handler.CmpGreaterThan(maskedIterationValues, vb);
            allDone = avx2Handler.AllSet(alreadyResolved, allSetArray);

            if (allDone || ++numIterations >= MaxIterations)
                break;

            //a2 * a2
            va = avx2Handler.Load(a2);
            vr = avx2Handler.Mult(va, va);
            avx2Handler.Store(aSquared, vr);

            //b2 * b2
            va = avx2Handler.Load(b2);
            vr = avx2Handler.Mult(va, va);
            avx2Handler.Store(bSquared, vr);

            //a2 * a2 - b2 * b2
            va = avx2Handler.Load(aSquared);
            vb = avx2Handler.Load(bSquared);
            vr = avx2Handler.Subtract(va, vb);
            avx2Handler.Store(a1, vr);

            //a1 += ax
            va = avx2Handler.Load(a1);
            vb = avx2Handler.Load(ax);
            vr = avx2Handler.Add(va, vb);
            avx2Handler.Store(a1, vr);

            //b1 = (2 * a2 * b2);
            va = avx2Handler.Set1(2);
            vb = avx2Handler.Load(a2);
            vr = avx2Handler.Mult(va, vb);
            avx2Handler.Store(b1, vr);
            va = avx2Handler.Load(b2);
            vb = avx2Handler.Load(b1);
            vr = avx2Handler.Mult(va, vb);
            avx2Handler.Store(b1, vr);

            //b1 += ay;
            va = avx2Handler.Load(b1);
            vb = avx2Handler.Set1(ay);
            vr = avx2Handler.Add(va, vb);
            avx2Handler.Store(b1, vr);

            //a1 * a1
            va = avx2Handler.Load(a1);
            vr = avx2Handler.Mult(va, va);
            avx2Handler.Store(aSquared, vr);

            //b1 * b1
            va = avx2Handler.Load(b1);
            vr = avx2Handler.Mult(va, va);
            avx2Handler.Store(bSquared, vr);

            //mod2Sq = (a1 * a1) + (b1 * b1);
            va = avx2Handler.Load(aSquared);
            vb = avx2Handler.Load(bSquared);
            vr = avx2Handler.Add(va, vb);
            avx2Handler.Store(mod2Sq, vr);

            //compare with threshold
            va = avx2Handler.Load(mod2Sq);
            vb = avx2Handler.Set1(newParams.m_limit);
            resolvedNow = avx2Handler.CmpGreaterThan(va, vb);

            //identify pixels which have fulfilled the exit condition
            vb = avx2Handler.Set1(0);
            alreadyResolved = avx2Handler.CmpGreaterThan(maskedIterationValues, vb);

            calcIterationValues = avx2Handler.Set1(numIterations);
            //prepare the required mix of iteration count values from
            //the mix of already resolved pixels and the remaining pixels still running with the current count
            vr = avx2Handler.Blend(calcIterationValues, maskedIterationValues, alreadyResolved);
            va = maskedIterationValues;

            //blend already fixed iteration count values with the current iteration count
            //(for any pixels which have just finished their computation loop now)
            maskedIterationValues = avx2Handler.Blend(va, vr, resolvedNow);

            alreadyResolved = avx2Handler.CmpGreaterThan(maskedIterationValues, vb);
            allDone = avx2Handler.AllSet(alreadyResolved, allSetArray);

        } while (!allDone && !abort);

        avx2Handler.Store(calculatedIterations, maskedIterationValues);

        for (int i = 0; i < numPixels; ++i)
        {
            if (x + i < newParams.m_maxX)
            {
                const int calculatedValue = calculatedIterations[i];
                result += calculatedValue != 0 ? calculatedValue : MaxIterations;
                
               if (currentPixelIndex < (resultData.m_rawResultData->size()) &&
                calculatedValue < MaxIterations && calculatedValue != 0) {
                (*(resultData.m_rawResultData))[currentPixelIndex] = colormap[static_cast<uint>(static_cast<T>(calculatedValue) * iterationColourScale)
                    % colormap.size()];
                }
               ++currentPixelIndex;
            }
        }
    }

    return result;
}

#endif //__AVX2__

