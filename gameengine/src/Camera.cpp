#include "gameengine/Camera.hpp"
#include "gameengine/IGameEngine.hpp"

using namespace LOGLW;

Camera::Camera()
{
    changeDelegate.addDelegate(
        [this]()
        {
            toggleProjectionChanged( true );
        } );
    IGameEngine::getInstance()->OnWindowsResize.addDelegate(
        [this]( std::uint32_t width, std::uint32_t height )
        {
            setSize( WindowSize{ static_cast<std::int32_t>( width ), static_cast<std::int32_t>( height ) } );
        } );
    syncSphericalFromEye();
}

void Camera::setProjectionType( const ProjectionType type )
{
    m_projectionType = type;
    changeDelegate.execute();
}

void Camera::setCameraMode( CameraMode mode )
{
    if( m_cameraMode == mode )
    {
        return;
    }

    m_cameraMode = mode;
    if( m_cameraMode == CameraMode::Spherical )
    {
        syncSphericalFromEye();
        syncEyeFromSpherical();
    }
    changeDelegate.execute();
}

CameraMode Camera::getCameraMode() const
{
    return m_cameraMode;
}

void Camera::setSpherical( float radius, float theta, float phi )
{
    m_cameraMode = CameraMode::Spherical;
    m_spherical.setR( radius );
    m_spherical.setTheta( theta );
    m_spherical.setPhi( phi );
    syncEyeFromSpherical();
    changeDelegate.execute();
}

void Camera::setSphericalRadius( float radius )
{
    m_cameraMode = CameraMode::Spherical;
    m_spherical.setR( radius );
    syncEyeFromSpherical();
    changeDelegate.execute();
}

void Camera::setSphericalTheta( float theta )
{
    m_cameraMode = CameraMode::Spherical;
    m_spherical.setTheta( theta );
    syncEyeFromSpherical();
    changeDelegate.execute();
}

void Camera::setSphericalPhi( float phi )
{
    m_cameraMode = CameraMode::Spherical;
    m_spherical.setPhi( phi );
    syncEyeFromSpherical();
    changeDelegate.execute();
}

float Camera::getSphericalRadius() const
{
    return m_spherical.getR();
}

float Camera::getSphericalTheta() const
{
    return m_spherical.getTheta();
}

float Camera::getSphericalPhi() const
{
    return m_spherical.getPhi();
}

const CUL::MATH::SphericalCoord<float>& Camera::getSpherical() const
{
    return m_spherical;
}

void Camera::syncEyeFromSpherical()
{
    float offsetX = 0.f;
    float offsetY = 0.f;
    float offsetZ = 0.f;
    m_spherical.toCarthezian( offsetX, offsetY, offsetZ );
    m_pos = m_target + glm::vec3{ offsetX, offsetY, offsetZ };
}

void Camera::syncSphericalFromEye()
{
    const glm::vec3 offset = m_pos - m_target;
    const float lengthSq = offset.x * offset.x + offset.y * offset.y + offset.z * offset.z;
    if( lengthSq <= 0.0000001f )
    {
        m_spherical.setR( 0.f );
        return;
    }
    m_spherical.fromCarthezian( offset.x, offset.y, offset.z );
}

glm::mat4 Camera::getViewMatrix() const
{
    glm::mat4 viewMatrix = glm::lookAt( m_pos, m_target, m_up );
    return viewMatrix;
}

glm::mat4 Camera::getProjectionMatrix() const
{
    glm::mat4 projection = glm::perspective( glm::radians( m_fov ), m_aspectRatio, m_zNear, m_target.z );
    return projection;
}

float Camera::getLeft() const
{
    return m_left;
}

float Camera::getRight() const
{
    return m_right;
}

float Camera::getTop() const
{
    return m_top;
}

float Camera::getBottom() const
{
    return m_bottom;
}

void Camera::setZNear( float zNear )
{
    m_zNear = zNear;
    changeDelegate.execute();
}

float Camera::getZnear() const
{
    return m_zNear;
}

void Camera::setZfar( float inZfar )
{
    m_zFar = inZfar;
    changeDelegate.execute();
}

float Camera::getZfar() const
{
    return m_zFar;
}

float Camera::getFov() const
{
    return m_fov;
}

void Camera::setAspectRatio( float value )
{
    m_aspectRatio = value;
    changeDelegate.execute();
}

float Camera::getAspectRatio() const
{
    return m_aspectRatio;
}

const glm::vec3& Camera::getCenter() const
{
    return m_target;
}

const glm::vec3& Camera::getEye() const
{
    return m_pos;
}

const glm::vec3& Camera::getUp() const
{
    return m_up;
}

void Camera::setUp( const glm::vec3& pos )
{
    m_up = pos;
    changeDelegate.execute();
}

void Camera::setFov( float val )
{
    m_fov = val;
    changeDelegate.execute();
}

void Camera::setSize( const WindowSize& winSize )
{
    m_size = winSize;

    m_left = m_target.x - 0.5f * (float)m_size.w;
    m_right = m_target.x + 0.5f * (float)m_size.w;

    m_bottom = m_target.y - 0.5f * (float)m_size.h;
    m_top = m_target.y + 0.5f * (float)m_size.h;

    changeDelegate.execute();
}

void Camera::setEyePos( const glm::vec3& pos )
{
    m_pos = pos;
    if( m_cameraMode == CameraMode::Spherical )
    {
        syncSphericalFromEye();
        syncEyeFromSpherical();
    }
    changeDelegate.execute();
}

void Camera::setCenter( const glm::vec3& pos )
{
    m_target = pos;
    if( m_cameraMode == CameraMode::Spherical )
    {
        syncEyeFromSpherical();
    }
    else
    {
        syncSphericalFromEye();
    }
    changeDelegate.execute();
}

void Camera::toggleDepthTest( bool enable )
{
    m_depthTest = enable;
    changeDelegate.execute();
}

bool Camera::getDepthTestIsEnabled() const
{
    return m_depthTest;
}

bool Camera::getProjectionChanged() const
{
    return m_projectionDataChanged;
}

void Camera::toggleProjectionChanged( bool hasChanged )
{
    m_projectionDataChanged = hasChanged;
}

Pos Camera::screenPixelToNormalizedCoordinates( std::uint32_t x, std::uint32_t y ) const
{
    Pos result;

    const float aspect = float( m_size.w ) / float( m_size.h );
    result.x = ( ( x + 0.5f ) / m_size.w * 2.f - 1.f ) * aspect;
    result.y = 1.f - ( y + 0.5f ) / m_size.h * 2.f;

    return result;
}

ProjectionType Camera::getProjectionType() const
{
    return m_projectionType;
}

Camera::~Camera()
{
}