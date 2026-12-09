#pragma once

#include "CUL/IMPORT_GLM.hpp"
#include "CUL/STL_IMPORTS/STD_inttypes.hpp"

namespace LOGLW
{
struct S_RGBA_I
{
    std::uint8_t Red{ 0u };
    std::uint8_t Green{ 0u };
    std::uint8_t Blue{ 0u };
    std::uint8_t Alpha{ 0u };

    constexpr S_RGBA_I() = default;

    constexpr S_RGBA_I( std::uint8_t inRed, std::uint8_t inGreen, std::uint8_t inBlue, std::uint8_t inAlpha )
        : Red( inRed ), Green( inGreen ), Blue( inBlue ), Alpha( inAlpha )
    {
    }

    // Channels are clamped to [0, 1] and rounded to the nearest 0-255 value.
    explicit S_RGBA_I( const glm::vec4& inColor )
        : Red( toChannel( inColor.r ) ),
          Green( toChannel( inColor.g ) ),
          Blue( toChannel( inColor.b ) ),
          Alpha( toChannel( inColor.a ) )
    {
    }

    // Channels are mapped from 0-255 to [0, 1].
    explicit operator glm::vec4() const
    {
        return glm::vec4( static_cast<float>( Red ), static_cast<float>( Green ), static_cast<float>( Blue ),
                          static_cast<float>( Alpha ) ) /
               255.f;
    }

private:
    static std::uint8_t toChannel( float inValue )
    {
        return static_cast<std::uint8_t>( glm::clamp( inValue, 0.f, 1.f ) * 255.f + 0.5f );
    }
};

struct S_RGBA_F
{
    float Red{ 0.f };
    float Green{ 0.f };
    float Blue{ 0.f };
    float Alpha{ 0.f };

    constexpr S_RGBA_F() = default;

    constexpr S_RGBA_F( float inRed, float inGreen, float inBlue, float inAlpha )
        : Red( inRed ), Green( inGreen ), Blue( inBlue ), Alpha( inAlpha )
    {
    }

    explicit S_RGBA_F( const glm::vec4& inColor )
        : Red( inColor.r ), Green( inColor.g ), Blue( inColor.b ), Alpha( inColor.a )
    {
    }

    explicit operator glm::vec4() const
    {
        return glm::vec4( Red, Green, Blue, Alpha );
    }
};

S_RGBA_I convertToRGBAI( const S_RGBA_F& color );

}  // namespace LOGLW
