#include "ComputeTaskGenerator.h"
#include "ParameterMaker.h"
#include "renderworker.h"

#if defined(WIN32) && defined(__AVX2__) || defined(USE_SIMD_AVX2)
#include <immintrin.h>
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
                    const uint MaxIterations = RenderWorker::calcMaxIterations(pass);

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

#include <cstdint>

#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif

static void cpuid(
    int leaf, int subleaf,
    int& eax, int& ebx, int& ecx, int& edx)
{
#if defined(_MSC_VER)
    int regs[4];
    __cpuidex(regs, leaf, subleaf);
    eax = regs[0];
    ebx = regs[1];
    ecx = regs[2];
    edx = regs[3];
#else
    unsigned int a, b, c, d;
    __cpuid_count(leaf, subleaf, a, b, c, d);
    eax = (int)a;
    ebx = (int)b;
    ecx = (int)c;
    edx = (int)d;
#endif
}

static uint64_t xgetbv(uint32_t index)
{
#if defined(_MSC_VER)
    return _xgetbv(index);
#else
    uint32_t eax, edx;
    __asm__ volatile(
        "xgetbv"
        : "=a"(eax), "=d"(edx)
        : "c"(index)
        );
    return ((uint64_t)edx << 32) | eax;
#endif
}

bool has_avx512f()
{
    int eax, ebx, ecx, edx;

    // Check maximum supported CPUID leaf.
    cpuid(0, 0, eax, ebx, ecx, edx);
    if (eax < 7)
        return false;

    // Check OSXSAVE and AVX support.
    cpuid(1, 0, eax, ebx, ecx, edx);

    constexpr int OSXSAVE = 1 << 27;
    constexpr int AVX = 1 << 28;

    if (!(ecx & OSXSAVE) || !(ecx & AVX))
        return false;

    // Check that the OS enables XMM, YMM, opmask,
    // upper ZMM registers, and ZMM16-ZMM31 state.
    constexpr uint64_t AVX512_STATE = 0xE6;

    if ((xgetbv(0) & AVX512_STATE) != AVX512_STATE)
        return false;

    // CPUID leaf 7, subleaf 0, EBX bit 16 = AVX512F.
    cpuid(7, 0, eax, ebx, ecx, edx);

    constexpr int AVX512F = 1 << 16;

    return (ebx & AVX512F) != 0;
}

template<typename T> requires IsFloatingTypeForAVX2Operations<T>
ComputeTaskGenerator<T, 0>::ComputeTaskGenerator(RenderWorker& workerOwner) : workerOwner(workerOwner) {}

template <typename T>  requires IsFloatingTypeForAVX2Operations<T>
RenderWorker::computeFunction ComputeTaskGenerator<T, 0>::generateComputeTask()
{
    return ([this](const ComputedDataSegment& segment, const bool& abort, int& currentPixelIndex, MandelBrotRenderer::ComputeTaskResults& resultData, int y)
    {
#if defined(DEBUG_RAW_DATA)
        const bool isDebugRow = y == 0;
#endif

        const uint pass = workerOwner.getPassValue();
        const uint MaxIterations = RenderWorker::calcMaxIterations(pass);

        const auto limit = static_cast<T>(4);

        //generate parameters appropriate to the task and chosen numeric type
        MandelBrotRenderer::Int128 fixedScaling{ 1 };

#if defined(_MSC_VER) || defined(USE_SIMD_AVX512_FOR_GCC)

        bool useAVX512 = has_avx512f();
#endif

        const ParameterMaker<T> newParams(segment, limit, fixedScaling);
        const T scaledYOrigin = newParams.m_originY + (static_cast<T>(y) * newParams.m_scaleFactor);

        const MandelBrotRenderer::setType setToGenerate = workerOwner.getSetToGenerate();
        const T ay = static_cast<T>((setToGenerate == MandelBrotRenderer::setType::mandelbrot) ? scaledYOrigin : newParams.m_originY);

        const MandelBrotRenderer::colorMapStore& colormap = workerOwner.getColormap();
        const T iterationColourScale = static_cast<T>(workerOwner.getIterationColourScale());

#if defined(_MSC_VER) || defined(USE_SIMD_AVX512_FOR_GCC)
        const uint calcIterationsDone = useAVX512 ?
            doAVXMandelbrotCalc<T, true>(newParams, scaledYOrigin, ay, MaxIterations, currentPixelIndex, resultData, colormap, iterationColourScale, abort, setToGenerate):

#else
    const uint calcIterationsDone =
#endif
            doAVXMandelbrotCalc<T, false>(newParams, scaledYOrigin, ay, MaxIterations, currentPixelIndex, resultData, colormap, iterationColourScale, abort, setToGenerate);


        resultData.m_iterationSum += calcIterationsDone;
    });
}

#endif

#if defined(WIN32) && defined(__AVX2__) || defined(USE_SIMD_AVX2)

namespace MandelBrotRenderer
{
#define CAT_IMPL(a, b) a##b
#define CAT(a, b) CAT_IMPL(a, b)

#define FN_IMPL(A, B, C, D) CAT(CAT(C, A), CAT(D, B))
//assemble an AVX2 Handler using the hand-coded attributes given
//to expose the required types and functions to call
#define AVX2_IMPLEMENTATION(FN_SUFFIX, AVX2_TYPE, PARAMETER_TYPE, BIT_WIDTH)    \
    using Array = AVX2_TYPE;                                                    \
    AVX2_TYPE Load(const PARAMETER_TYPE* a)                                     \
    {                                                                           \
        return FN_IMPL(BIT_WIDTH, FN_SUFFIX, _mm, _load_)(a);                   \
    }                                                                           \
                                                                                \
    void Store(PARAMETER_TYPE* a, AVX2_TYPE v)                                  \
    {                                                                           \
        return FN_IMPL(BIT_WIDTH, FN_SUFFIX, _mm, _store_)(a, v);               \
    }                                                                           \
                                                                                \
    AVX2_TYPE Mult(AVX2_TYPE a, AVX2_TYPE b)                                    \
    {                                                                           \
        return FN_IMPL(BIT_WIDTH, FN_SUFFIX, _mm, _mul_)(a, b);                 \
    }                                                                           \
                                                                                \
    AVX2_TYPE Add(AVX2_TYPE a, AVX2_TYPE b)                                     \
    {                                                                           \
        return FN_IMPL(BIT_WIDTH, FN_SUFFIX, _mm, _add_)(a, b);                 \
    }                                                                           \
                                                                                \
    AVX2_TYPE Subtract(AVX2_TYPE a, AVX2_TYPE b)                                \
    {                                                                           \
        return FN_IMPL(BIT_WIDTH, FN_SUFFIX, _mm, _sub_)(a, b);                 \
    }                                                                           \
                                                                                \
    AVX2_TYPE Set1(PARAMETER_TYPE v)                                            \
    {                                                                           \
        return FN_IMPL(BIT_WIDTH, FN_SUFFIX, _mm, _set1_)(v);                   \
    }                                                                           


    template<typename T, bool useAVX_512 = false>
    struct AVX2Handler;

    template<>
    struct AVX2Handler<double, false>
    {
        AVX2_IMPLEMENTATION(pd, __m256d, double, 256);

        static constexpr int AVX2_VEC_WIDTH = 4;
    };

    template<>
    struct AVX2Handler<float, false>
    {
        AVX2_IMPLEMENTATION(ps, __m256, float, 256);

        static constexpr int AVX2_VEC_WIDTH = 8;
    };

#if defined(WIN32) || defined(USE_SIMD_AVX512_FOR_GCC)

    template<>
    struct AVX2Handler<double, true>
    {
        AVX2_IMPLEMENTATION(pd, __m512d, double, 512);

        static constexpr int AVX2_VEC_WIDTH = 8;
    };

    template<>
    struct AVX2Handler<float, true>
    {
        AVX2_IMPLEMENTATION(ps, __m512, float, 512);

        static constexpr int AVX2_VEC_WIDTH = 16;
    };
#endif
};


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


template<typename T, bool U> requires IsFloatingTypeForAVX2Operations<T>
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
    const MandelBrotRenderer::setType& setToGenerate)
{
    uint result = 0;

    //prepare an AVX2 handler object which will ensure
    //the correct AVX2 functions and types are used for the templated
    //variable type
    MandelBrotRenderer::AVX2Handler<T, U> avx2Handler;

    constexpr int numPixels = avx2Handler.AVX2_VEC_WIDTH;
    alignas(32) T ax[numPixels]{};
    alignas(32) T a1[numPixels]{};
    alignas(32) T b1[numPixels]{};
    alignas(32) T a2[numPixels]{};
    alignas(32) T b2[numPixels]{};
    alignas(32) bool pixelValueResolved[numPixels]{};

    alignas(32) T aSquared[numPixels]{};
    alignas(32) T bSquared[numPixels]{};
    alignas(32) T mod2Sq[numPixels]{};
    alignas(32) uint calculatedIterations[numPixels]{};

    for (int x = newParams.m_minX; x < newParams.m_maxX && !abort; x += numPixels) {

        for (int i = 0; i < numPixels; ++i)
        {
            ax[i] = (setToGenerate == MandelBrotRenderer::setType::mandelbrot) ? newParams.m_originX + (static_cast<T>(x + i) * newParams.m_scaleFactor) :
                newParams.m_originX;
        }

        for (int i = 0; i < numPixels; ++i)
        {
            a1[i] = (setToGenerate == MandelBrotRenderer::setType::mandelbrot) ? ax[i] : newParams.m_originX + (static_cast<T>(x + i) * newParams.m_scaleFactor);
            b1[i] = (setToGenerate == MandelBrotRenderer::setType::mandelbrot) ? ay : scaledYOrigin;
            pixelValueResolved[i] = false;
        }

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
            typename MandelBrotRenderer::AVX2Handler<T,U>::Array va = avx2Handler.Load(a1);
            typename MandelBrotRenderer::AVX2Handler<T,U>::Array vr = avx2Handler.Mult(va, va);
            avx2Handler.Store(aSquared, vr);

            //2) b1 * b1
            va = avx2Handler.Load(b1);
            vr = avx2Handler.Mult(va, va);
            avx2Handler.Store(bSquared, vr);
            
            //a1 * a1 - b1 * b1
            va = avx2Handler.Load(aSquared);
            typename MandelBrotRenderer::AVX2Handler<T, U>::Array vb = avx2Handler.Load(bSquared);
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
    
            bool flagsChanged = false;
            for (int i = 0; i < numPixels; ++i)
            {
                if (!pixelValueResolved[i] && mod2Sq[i] > newParams.m_limit)
                {
                    pixelValueResolved[i] = true;
                    calculatedIterations[i] = numIterations;
                    flagsChanged = true;
                }
            }

            if (flagsChanged)
            {
                allDone = AllValuesAreTrue<numPixels>(pixelValueResolved);
            }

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

            flagsChanged = false;
            for (int i = 0; i < numPixels; ++i)
            {
                if (!pixelValueResolved[i] &&
                    mod2Sq[i] > newParams.m_limit)
                {
                    pixelValueResolved[i] = true;
                    calculatedIterations[i] = numIterations;
                    flagsChanged = true;
                }
            }

            if (flagsChanged)
            {
                allDone = AllValuesAreTrue<numPixels>(pixelValueResolved);
            }
        } while (!allDone && !abort);

        for (int i = 0; i < numPixels; ++i)
        {
            if (x + i < newParams.m_maxX)
            {
                const int calculatedValue = pixelValueResolved[i] ? calculatedIterations[i] : 0;
                result += pixelValueResolved[i] ? calculatedValue : MaxIterations;
                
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

