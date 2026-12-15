#ifndef MANDELBROTRENDERER_H
#define MANDELBROTRENDERER_H

#include <QtGlobal>
#include <functional>
#include <QSize>
#include <QPoint>
#include <QDataStream>
#include <QString>

#include <vector>
#include <map>

#ifdef __GNUC__
#include <quadmath.h>
#endif

#if defined(_WIN32)
#include <intrin.h>
#endif

#include <ios>
#include <sstream>
#include <memory_resource>

#include <boost/multiprecision/cpp_int.hpp>
#include <boost/multiprecision/cpp_bin_float.hpp>



namespace MandelBrotRenderer
{
    uint rgbFromWaveLength(double wave);

    enum class computeState { computeIdle, computeRunning, computeHalting };
    enum class threadState { disabled = 0, starting = 1, idle = 2, waiting = 3, busy = 4, shared = 5, restarted = 6, finishing = 7 };
    enum class threadAlgorithm { uniform, dynamic };
    enum class dynamicThreadAction { requestTask, splitTask };

    enum class internalDataType { singlePrecisionFloat = 0, doublePrecisionFloat = 1, customFloat20 =  2,
                                  float20dd = 3, float30dd = 4, float50dd = 5,

                                 float80 = 6, float128 = 7, float256 = 8, int32 = 9, int64 = 10, int128 = 11,  unknownType = -1 };

    enum class setType { mandelbrot = 0, julia = 1 };

    using haltChecker   = std::function<bool(void)>;
    using atomicInt     = std::atomic<uint>;
    using PooledUintVector = std::pmr::vector<uint>;
    using uintVectorAllocator = std::pmr::polymorphic_allocator<PooledUintVector>;
    using MQintVector   = QVector<int>;
#if defined(_WIN32)
    using Int128    = boost::multiprecision::int128_t;
    using Float80   = boost::multiprecision::cpp_bin_float_double_extended;
    using Float128  = boost::multiprecision::cpp_bin_float_quad;
#else
    using Int128   = __int128_t;
    using Float80  = __float80;
#if (PREFER_BOOST_MULTIPRECISION_FLOAT_128 == 1)
    using Float128 = boost::multiprecision::cpp_bin_float_quad;
#else
    using Float128 = __float128;
#endif //PREFER_BOOST_MULTIPRECISION_FLOAT_128==1
#endif //_WIN32
    using Float256 = boost::multiprecision::cpp_bin_float_oct;

    using CoordValue = QString;

    using CoordResult = std::pair<QString, bool>;
    using DoubleResult = std::pair<double, bool>;
    using PreciseFloatStandardType = Float256;
    constexpr int PreciseFloatStandardTypeDigits = std::numeric_limits<PreciseFloatStandardType>::max_digits10 + 10;

#if defined (ALLOCATE_EXTRA_CHARACTERS_FOR_STANDARD_VALUE)
    constexpr int PreciseFloatStandardNumDigits = PreciseFloatStandardTypeDigits;
#else
    constexpr int PreciseFloatStandardNumDigits = std::numeric_limits<PreciseFloatStandardType>::max_digits10;
#endif

    using PreciseFloatResult = std::pair<PreciseFloatStandardType, bool>;

    using CustomFloat = boost::multiprecision::number<boost::multiprecision::cpp_bin_float<18, boost::multiprecision::backends::digit_base_10, void, boost::int16_t, -63, 64>>;
    using Float20dd = boost::multiprecision::number<boost::multiprecision::cpp_bin_float<20>>;
    using Float30dd = boost::multiprecision::number<boost::multiprecision::cpp_bin_float<30>>;
    using Float50dd = boost::multiprecision::cpp_bin_float_50;

    using TypePrecisonMap = std::map<internalDataType, int>;

    constexpr double    notYetInitializedDouble = -1.0;
    constexpr int       notYetInitializedInt    = -1;
    constexpr qint64   notYetInitializedInt64  = -1;

    constexpr int       detailedValueStringLength = 100;

    static constexpr int nonExistentSegmentIndex = -1;
    static constexpr int nonExistentPixelLinePosition = -1;
    static constexpr int notYetInitializedValue = 0x0BADCAFE;
    static constexpr int MIN_NUM_UNUSED_THREADS = 2;
    static constexpr int MIN_NUM_WORKER_THREADS = 1;
    static constexpr int MAX_NUM_WORKER_THREADS = 32;
    static constexpr int MAX_PASSES = 8;
    static constexpr int defaultNumPassesValue = MAX_PASSES - 2;
    static constexpr int TRANSIENT_MESSAGE_DURATION_IN_MS = 1500;

    static constexpr size_t numStates = 8;
    static constexpr uint DefaultColormapSize = 4096;

    static constexpr int MAX_RENDER_SIZE_X = 4096;
    static constexpr int MAX_RENDER_SIZE_Y = 3072;

    //misc Qt GUI parameters
    static constexpr int ThreadIndicatorFrameWidth = 4;

    static constexpr internalDataType defaultRendererType = internalDataType::doublePrecisionFloat;

    using colorMapStore = PooledUintVector;

#ifdef _WIN32
    using std::enable_if_t;
#else
 template <bool Condition, typename T = void>
    using enable_if_t = typename std::enable_if<Condition, T>::type;
#endif

    template <typename E>
    constexpr decltype(auto) toUnderlyingType(E enumerator) noexcept
    {
        return static_cast<std::underlying_type_t<E>>(enumerator);
    }

    enum class boolDescriptionMode { on_off = 0, true_false = 1 };

    const QString& getBoolValueAsString(bool value, boolDescriptionMode mode = boolDescriptionMode::on_off);

    struct RendererData
    {
        int m_pendingNumWorkerThreads;
        int m_currentNumPassValue;
        int m_nextNumPassValue;
        bool m_threadMediatorEnabled;
        int m_iterationUpperLimit;
        int m_colorMapSize;
        internalDataType m_numericType;
        qint64 m_iterationSumCount;
    };

    struct RenderState
    {
        /* InformationDisplay settings */
            bool m_detailedDisplayEnabled;

        /* MainWindow settings */
            QSize m_size;
            QPoint m_pos;

        /* RenderParameters settings */
            CoordValue m_originX;
            CoordValue m_originY;
            CoordValue m_curScale;
            CoordValue m_pixmapScale;

        /* Renderer settings */
            bool m_threadMediatorEnabled;
            int m_iterationUpperLimit;
            int m_colorMapSize;
            internalDataType m_numericType;
    };

    struct ComputeTaskResults
    {
        PooledUintVector*   m_rawResultData;
#if defined(DEBUG_RAW_DATA)
        PooledUintVector* m_rawIterationsData;
#endif
        qint64         m_iterationSum;
    };

    QDataStream& operator << (QDataStream &outputStream, const RenderState& state);
    QDataStream& operator >> (QDataStream &inputStream, RenderState& state);

    using CoordinateListenerConfig = int;
    static constexpr int CoordinateListenerfullPrecision = -1;

    class CoordinateListener
    {
    public:
        CoordinateListener() = default;
        virtual ~CoordinateListener() = default;
        virtual void updateCoordData(const QString& originX, const QString& originY,
                                     const QString& width, const QString& height) = 0;
        CoordinateListener(const CoordinateListener&) = delete;
        CoordinateListener(CoordinateListener&&) = delete;
        CoordinateListener& operator= (const CoordinateListener&) = delete;
        CoordinateListener& operator= (CoordinateListener&&) = delete;
    };

    using ListenerGroup = std::vector<std::pair<MandelBrotRenderer::CoordinateListener*,
        MandelBrotRenderer::CoordinateListenerConfig>>;

    struct RegionLimits
    {
        explicit RegionLimits(double xMin, double xMax, double yMin, double yMax) : m_xMin(xMin), m_xMax(xMax), m_yMin(yMin), m_yMax(yMax) {}

        const double m_xMin;
        const double m_xMax;
        const double m_yMin;
        const double m_yMax;
    };

    template <typename T>
    std::stringstream GetStringRepresentation(T value)
    {
        std::stringstream result;
        result.precision(PreciseFloatStandardNumDigits);
        result.flags(std::ios_base::fmtflags(std::ios_base::scientific));

        result << value;

        return result;

    }

    template <typename T>
    std::stringstream GetFixedStringRepresentation(T value)
    {
        std::stringstream result;
        result.precision(PreciseFloatStandardNumDigits);
        result.flags(std::ios_base::fmtflags(std::ios_base::fixed));

        result << value;

        return result;

    }

    template <typename T>
    T generateScaledInteger(PreciseFloatStandardType value, PreciseFloatStandardType scalingUpFactor, int shiftDown)
    {
        value *= scalingUpFactor;
        return static_cast<T>(value);
    }

    template <typename T>
    T generateScaledIntegerFromPreciseString(PreciseFloatResult floatValue, PreciseFloatStandardType scalingUpFactor, int shiftDown)
    {
        return generateScaledInteger<T>(floatValue.first, scalingUpFactor, shiftDown);
    }

}

#endif // MANDELBROTRENDERER_H
