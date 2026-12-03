#include "gameengine/Render/FrameTimeManager.hpp"
#include "CUL/Profiling/Profiler.hpp"
#include "CUL/STL_IMPORTS/STD_thread.hpp"

namespace LOGLW
{
static constexpr float g_e106{ 1000000.f };
static constexpr float g_e109{ 1000000000.f };

FrameTimeManager::FrameTimeManager()
{
    m_samplesNs.setCapacity( 32u );
}

void FrameTimeManager::setFrameLengthMs( float inFrameLengthMs )
{
    m_targetFrameTimeNs = inFrameLengthMs * g_e106;
}

void FrameTimeManager::setTargetFPS( float inTargetFPS )
{
    m_targetFrameTimeNs = g_e109 / inTargetFPS;
}

void FrameTimeManager::setSamplesCount( std::size_t inSamplesCount )
{
    m_samplesNs.setCapacity( inSamplesCount );
}

float FrameTimeManager::getTargetFrameTimeNS() const
{
    return m_targetFrameTimeNs;
}

float FrameTimeManager::getTargetFrameTimeMS() const
{
    return m_targetFrameTimeNs / g_e106;
}

float FrameTimeManager::getAvgFrameTimeNS() const
{
    return m_samplesNs.getAverage();
}

float FrameTimeManager::getAvgFrameTimeMS() const
{
    return m_samplesNs.getAverage() / g_e106;
}

float FrameTimeManager::getAvgFPS() const
{
    const float averageSaFrameTimeNs = m_samplesNs.getAverage();
    return g_e109 / averageSaFrameTimeNs;
}

float FrameTimeManager::getTargetFPS() const
{
    return g_e109 / m_targetFrameTimeNs;
}

void FrameTimeManager::startFrame()
{
    m_frameStart = m_clock.now();
}

void FrameTimeManager::endFrame()
{
    ProfilerScope( "FrameTimeManager::endFrame" );

    m_frameEnd = m_clock.now();
    const auto difference = m_frameEnd - m_frameStart;
    m_lastFrameTimeNs = std::chrono::duration_cast<std::chrono::nanoseconds>( difference ).count();
    const float differenceNs = m_targetFrameTimeNs - m_lastFrameTimeNs;
    if( differenceNs > 0 )
    {
        std::this_thread::sleep_for( std::chrono::nanoseconds( static_cast<std::uint64_t>( differenceNs ) ) );
    }
    const float frameTime = differenceNs > 0.f ? m_lastFrameTimeNs + differenceNs : m_lastFrameTimeNs;
    m_samplesNs.add( frameTime );
}

FrameTimeManager::~FrameTimeManager()
{
}

}  // namespace LOGLW