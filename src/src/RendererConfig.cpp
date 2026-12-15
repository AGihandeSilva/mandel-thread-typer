#include "RendererConfig.h"

#include <QFile>
#include <QDataStream>
#include "PrecisionHandler.h"

using MandelBrotRenderer::generateFloatFromPreciseString;
using MandelBrotRenderer::DoubleResult;

RendererConfig::RendererConfig(bool detailedDisplayEnabled,
                   QSize size, QPoint pos, const MandelBrotRenderer::CoordValue& originX, const MandelBrotRenderer::CoordValue& originY,
                   const MandelBrotRenderer::CoordValue& curScale, const MandelBrotRenderer::CoordValue& pixmapScale,
                   bool threadMediatorEnabled, int iterationUpperLimit, int colorMapSize, MandelBrotRenderer::internalDataType dataType) :

    state { .m_detailedDisplayEnabled = detailedDisplayEnabled, 
            .m_size = size, 
            .m_pos = pos, 
            .m_originX = originX, 
            .m_originY = originY, 
            .m_curScale = curScale,
            .m_pixmapScale = pixmapScale, 
            .m_threadMediatorEnabled = threadMediatorEnabled, 
            .m_iterationUpperLimit = iterationUpperLimit, 
            .m_colorMapSize = colorMapSize,
            .m_numericType = dataType} {}

RendererConfig::RendererConfig(MandelBrotRenderer::RenderState&& state) : state(std::move(state)){}

bool RendererConfig::operator==(RendererConfig &rhs) const
{
    return (state == rhs.getState());
}

bool  RendererConfig::operator!=(RendererConfig &rhs) const
{
    return (!(*this == rhs));
}

bool RendererConfig::write(const QFileInfo& filePath)
{
    bool result = false;

    if (filePath.path().isEmpty()) {
            return false;
    }

    QFile outputFile(filePath.filePath());
    result = outputFile.open(QIODevice::WriteOnly);

    if (!result)
    {
            return result;
    }
    QDataStream out(&outputFile);

    out << state;

    result = (out.status() == QDataStream::Ok);

    return result;
}

std::pair<bool, RendererConfig> RendererConfig::createFromFile(const QFileInfo &filePath)
{
    bool result = false;

    RendererConfig configData;

    if (filePath.path().isEmpty()) {
            return std::make_pair(result, configData);
    }

    QFile inputFile(filePath.filePath());
    result = inputFile.open(QIODevice::ReadOnly);

    if (!result)
    {
            return std::make_pair(result, configData);
    }
    QDataStream in(&inputFile);

    in >> configData.state;

    result = (in.status() == QDataStream::Ok);

    return (std::make_pair(result, configData));
}

bool RendererConfig::sizeIsInvalid(const QSize &size) const
{
    return (size.isEmpty() ||
            size.width() > MandelBrotRenderer::MAX_RENDER_SIZE_X ||
            size.height() > MandelBrotRenderer::MAX_RENDER_SIZE_Y);
}

bool RendererConfig::getThreadMediatorEnabled() const
{
    return state.m_threadMediatorEnabled;
}

MandelBrotRenderer::internalDataType RendererConfig::getInternalDataType() const
{
    return state.m_numericType;
}

double RendererConfig::getPixmapScale() const
{
    DoubleResult pixmapScale_float = MandelBrotRenderer::generateFloatFromString(state.m_pixmapScale);
    Q_ASSERT(pixmapScale_float.second);
    return pixmapScale_float.second ? pixmapScale_float.first : 0.0;
}

double RendererConfig::getCurScale() const
{
    DoubleResult curScale_float = MandelBrotRenderer::generateFloatFromString(state.m_curScale);
    Q_ASSERT(curScale_float.second);
    return curScale_float.second ? curScale_float.first : 0.0;
}

double RendererConfig::getOriginY() const
{
    DoubleResult originY_float = MandelBrotRenderer::generateFloatFromString(state.m_originY);
    Q_ASSERT(originY_float.second);
    return originY_float.first;
}

const QString& RendererConfig::getPreciseOriginX() const
{
    return state.m_originX;
}

const QString& RendererConfig::getPreciseOriginY() const
{
    return state.m_originY;
}

const QString& RendererConfig::getPreciseCurScale() const
{
    return state.m_curScale;
}

const QString& RendererConfig::getPrecisePixmapScale() const
{
    return state.m_pixmapScale;
}

double RendererConfig::getOriginX() const
{
    DoubleResult originX_float = MandelBrotRenderer::generateFloatFromString(state.m_originX);
    Q_ASSERT(originX_float.second);
    return originX_float.first;
}

QPoint RendererConfig::getPos() const
{
    return state.m_pos;
}

QSize RendererConfig::getSize() const
{
    return state.m_size;
}

bool RendererConfig::getDetailedDisplayEnabled() const
{
    return state.m_detailedDisplayEnabled;
}

bool RendererConfig::checkLegality() const
{
    return !(sizeIsInvalid(state.m_size));
}
