#pragma once

#include "gameengine/Render/PixelFormats.hpp"

#include "CUL/STL_IMPORTS/STD_vector.hpp"
#include "CUL/STL_IMPORTS/STD_cstdint.hpp"
#include "CUL/IMPORT_GLM.hpp"

class Sphere;

namespace LOGLW
{
class IWidgetEditable;
}

struct SScene
{
    void init( std::uint32_t screenWidth, std::uint32_t screenHeight );
    void intersect( Sphere& inSphere );
    void calculateShader( LOGLW::IWidgetEditable* inWidget, const Sphere& inSphere );

    std::uint32_t Width{ 0u };
    std::uint32_t Height{ 0u };
    std::uint32_t PixelCount{ 0u };

    std::vector<glm::vec3> RayOrigins;
    std::vector<glm::vec3> RayDirections;
    std::vector<std::int32_t> Hits;
    std::vector<glm::vec3> HitPositions;
    std::vector<glm::vec3> HitNormals;


    glm::vec3 Eye;
    float ScreenZ = 0.f;

    LOGLW::S_RGBA_I EmptyPix;

    glm::vec3 LightSource;
    glm::vec4 Ambient;
    glm::vec4 LightColor;
};