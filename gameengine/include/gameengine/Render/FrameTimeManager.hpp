#pragma once

#include "gameengine/Import.hpp"

#include "CUL/Math/VariableWithAverageValue.hpp"
#include "CUL/STL_IMPORTS/STD_chrono.hpp"

namespace LOGLW
{
class FrameTimeManager
{
public:
    GAME_ENGINE_API FrameTimeManager();

    GAME_ENGINE_API void setFrameLengthMs( float inFrameLengthMs );
    GAME_ENGINE_API void setTargetFPS( float inTargetFPS );
    GAME_ENGINE_API void setSamplesCount( std::size_t inSamplesCount );

    GAME_ENGINE_API float getTargetFrameTimeNS() const;
    GAME_ENGINE_API float getTargetFrameTimeMS() const;
    GAME_ENGINE_API float getAvgFrameTimeNS() const;
    GAME_ENGINE_API float getAvgFrameTimeMS() const;

    GAME_ENGINE_API float getAvgFPS() const;
    GAME_ENGINE_API float getTargetFPS() const;

    GAME_ENGINE_API void startFrame();
    GAME_ENGINE_API void endFrame();

    GAME_ENGINE_API ~FrameTimeManager();

    FrameTimeManager( const FrameTimeManager& ) = delete;
    FrameTimeManager( FrameTimeManager&& ) = delete;
    FrameTimeManager& operator=( const FrameTimeManager& ) = delete;
    FrameTimeManager& operator=( FrameTimeManager&& ) = delete;

protected:
private:
    float m_targetFrameTimeNs{ 0u };
    float m_lastFrameTimeNs{ 0u };
    CUL::MATH::VariableWithAverageValue m_samplesNs;

    std::chrono::high_resolution_clock m_clock;
    std::chrono::high_resolution_clock::time_point m_frameStart;
    std::chrono::high_resolution_clock::time_point m_frameEnd;
};
}  // namespace LOGLW