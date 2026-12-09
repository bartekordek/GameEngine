#include "Scene.hpp"
#include "rt.hpp"
#include "gameengine/UI/WidgetEditable.hpp"
#include "CUL/Math/RayIntersect.hpp"

void SScene::init( std::uint32_t screenWidth, std::uint32_t screenHeight )
{
    Width = screenWidth;
    Height = screenHeight;

    PixelCount = screenWidth * screenHeight;
    RayOrigins.resize( PixelCount );
    RayDirections.resize( PixelCount );
    Hits.resize( PixelCount );
    HitPositions.resize( PixelCount );
    HitNormals.resize( PixelCount );

    // Background is stored as bytes. Conversion from glm::vec4 clamps and scales 0-1 -> 0-255.
    EmptyPix = LOGLW::S_RGBA_I{ glm::vec4( 0.2f, 0.7f, 0.8f, 1.f ) };
}

void SScene::intersect( Sphere& inSphere )
{
    CUL::Math::intersectRaySphereBatch( RayOrigins.data(), RayDirections.data(),
                                        static_cast<std::int32_t>( PixelCount ), inSphere.getCenter(),
                                        inSphere.getRadius(), Hits.data(), HitPositions.data(), HitNormals.data() );
}

void SScene::calculateShader( LOGLW::IWidgetEditable* inWidget, const Sphere& inSphere )
{
    for( std::uint32_t yPx = 0; yPx < Height; ++yPx )
    {
        for( std::uint32_t xPx = 0; xPx < Width; ++xPx )
        {
            const std::size_t i = static_cast<std::size_t>( yPx ) * Width + xPx;
            if( Hits[i] == 0 )
            {
                inWidget->updatePixelRaw( static_cast<std::uint32_t>( i ), EmptyPix );
                continue;
            }

            const glm::vec3 intersectionPoint = HitPositions[i];
            const glm::vec3 intersectionNormal = glm::normalize( HitNormals[i] );

            const glm::vec3 toLightVersor = glm::normalize( LightSource - intersectionPoint );

            // One convex sphere cannot cast a shadow on itself from an external light.
            // Skip the self-shadow ray; it only caused shadow acne (concentric speckles).
            const float ndotl = glm::max( 0.f, glm::dot( intersectionNormal, toLightVersor ) );
            const bool lightVisible = ndotl > 0.f;

            // color is already in 0-1 float space (Ambient, sphere color, LightColor).
            // Do NOT divide by 255 here. updatePixelRaw(S_RGBA_I{color}) scales 0-1 -> 0-255.
            glm::vec4 color = Ambient * inSphere.getColor();
            if( lightVisible )
            {
                color += inSphere.getColor() * LightColor * ndotl;
            }
            color = glm::clamp( color, 0.f, 1.f );
            inWidget->updatePixelRaw( static_cast<std::uint32_t>( i ), color );
        }
    }
}
