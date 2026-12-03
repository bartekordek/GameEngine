#include "FrameTimeManagerTests.hpp"

#include "gameengine/Render/FrameTimeManager.hpp"

#include "CUL/STL_IMPORTS/STD_thread.hpp"

using namespace LOGLW;

namespace
{
constexpr float g_e106{ 1000000.f };
constexpr float g_e109{ 1000000000.f };
constexpr float g_epsilonMs{ 0.001f };
constexpr float g_epsilonFps{ 0.01f };
}

FrameTimeManagerTests::FrameTimeManagerTests()
{
}

TEST_F( FrameTimeManagerTests, setTargetFPSUpdatesFrameTimes )
{
    FrameTimeManager ftm;
    constexpr float targetFps{ 60.f };

    ftm.setTargetFPS( targetFps );

    const float expectedNs = g_e109 / targetFps;
    const float expectedMs = expectedNs / g_e106;

    EXPECT_NEAR( ftm.getTargetFrameTimeNS(), expectedNs, expectedNs * 0.0001f );
    EXPECT_NEAR( ftm.getTargetFrameTimeMS(), expectedMs, g_epsilonMs );
    EXPECT_NEAR( ftm.getTargetFPS(), targetFps, g_epsilonFps );
}

TEST_F( FrameTimeManagerTests, setFrameLengthMsUpdatesTargetFPS )
{
    FrameTimeManager ftm;
    constexpr float frameLengthMs{ 20.f };

    ftm.setFrameLengthMs( frameLengthMs );

    EXPECT_NEAR( ftm.getTargetFrameTimeMS(), frameLengthMs, g_epsilonMs );
    EXPECT_NEAR( ftm.getTargetFrameTimeNS(), frameLengthMs * g_e106, frameLengthMs * g_e106 * 0.0001f );
    EXPECT_NEAR( ftm.getTargetFPS(), g_e109 / ( frameLengthMs * g_e106 ), g_epsilonFps );
}

TEST_F( FrameTimeManagerTests, setSamplesCountDoesNotCrash )
{
    FrameTimeManager ftm;
    ftm.setSamplesCount( 8u );
    ftm.setSamplesCount( 64u );
    ftm.setTargetFPS( 120.f );

    ftm.startFrame();
    ftm.endFrame();

    EXPECT_GT( ftm.getAvgFrameTimeNS(), 0.f );
}

TEST_F( FrameTimeManagerTests, endFramePadsToTargetWhenWorkIsShorter )
{
    FrameTimeManager ftm;
    constexpr float targetFps{ 200.f };
    ftm.setTargetFPS( targetFps );
    ftm.setSamplesCount( 4u );

    constexpr int frameCount{ 4 };
    for( int i = 0; i < frameCount; ++i )
    {
        ftm.startFrame();
        ftm.endFrame();
    }

    const float expectedNs = g_e109 / targetFps;
    EXPECT_NEAR( ftm.getAvgFrameTimeNS(), expectedNs, expectedNs * 0.15f );
    EXPECT_NEAR( ftm.getAvgFrameTimeMS(), expectedNs / g_e106, ( expectedNs / g_e106 ) * 0.15f );
    EXPECT_NEAR( ftm.getAvgFPS(), targetFps, targetFps * 0.15f );
}

TEST_F( FrameTimeManagerTests, endFrameRecordsActualTimeWhenWorkExceedsTarget )
{
    FrameTimeManager ftm;
    // Very high FPS so almost any sleep exceeds the target frame budget.
    ftm.setTargetFPS( 10000.f );
    ftm.setSamplesCount( 4u );

    constexpr int frameCount{ 3 };
    constexpr auto workDuration = std::chrono::milliseconds( 5 );
    for( int i = 0; i < frameCount; ++i )
    {
        ftm.startFrame();
        std::this_thread::sleep_for( workDuration );
        ftm.endFrame();
    }

    // Target is 0.1 ms; work is ~5 ms, so average should stay well above target.
    EXPECT_GT( ftm.getAvgFrameTimeMS(), 2.f );
    EXPECT_LT( ftm.getAvgFPS(), 500.f );
}
