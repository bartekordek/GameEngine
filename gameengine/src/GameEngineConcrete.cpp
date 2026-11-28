#include "GameEngineConcrete.hpp"

#include "gameengine/Camera.hpp"
#include "gameengine/Components/TransformComponent.hpp"
#include "gameengine/ExecuteType.hpp"
#include "gameengine/Primitives/Triangle.hpp"
#include "gameengine/VertexArray.hpp"

#include "LOGLWAdditionalDeps/ImportImgui.hpp"
#include "gameengine/Sprite.hpp"
#include "TextureConcrete.hpp"
#include "DeviceOpenGL.hpp"
#include "DX12/DeviceDX12.hpp"
#include "DX09/DeviceDX09.hpp"
#include "Renderer/Vulkan/DeviceVulkan.hpp"

#include "DebugUtil/DebugSystemBase.hpp"
#include "DebugUtil/DebugSystemParams.hpp"

#include "gameengine/ISDL2Wrapper.hpp"
#include "gameengine/Windowing/IWindow.hpp"
#include "gameengine/Input/MouseData.hpp"
#include "gameengine/Windowing/WinData.hpp"
#include "gameengine/Shaders/ShaderProgram.hpp"
#include "gameengine/Render/FrameTimeManager.hpp"
#include "gameengine/Render/ITextureFrameBuffer.hpp"

#include "CUL/Filesystem/FileFactory.hpp"
#include "CUL/GenericUtils/ConsoleUtilities.hpp"
#include "CUL/GenericUtils/SimpleAssert.hpp"
#include "CUL/ITimer.hpp"
#include "CUL/Math/Utils.hpp"
#include "CUL/JSON/INode.hpp"
#include "CUL/Profiling/Profiler.hpp"
#include "CUL/String/StringUtil.hpp"

#include "CUL/STL_IMPORTS/STD_iostream.hpp"
#include "CUL/STL_IMPORTS/STD_condition_variable.hpp"
#include "CUL/STL_IMPORTS/STD_exception.hpp"

#undef LoadImage
using namespace LOGLW;

GameEngineConcrete::GameEngineConcrete( LOGLW::ISDL2Wrapper* sdl2w, bool )
    : m_sdlW( sdl2w )
    , m_activeWindow( sdl2w->getMainWindow() )
    , m_cul( sdl2w->getCul() )
    , m_logger( sdl2w->getCul()->getLogger() )
    , m_uiService( *this )
{
    CUL::Assert::simple( nullptr != sdl2w, "NO SDL WRAPPER." );
    CUL::Assert::simple( nullptr != m_activeWindow, "NO WINDOW." );
    CUL::Assert::simple( nullptr != m_logger, "NO LOGGER." );

    auto initTask = [this]()
    {
        DebugSystemParams params;
        static_assert( (int)ETextureUnitIndex::UNIT_0 == GL_TEXTURE0,
                       "Incorrect texture unit mapping." );

        m_imageLoader = m_cul->getImageLoader();

        bool forceLegacy = false;

        const auto config = m_sdlW->getConfig();
        if( config )
        {
            const CUL::ThreeState threeState =
                config->getValue( "OPENGL_FORCE_LEGACY" ).toBool();
            forceLegacy = threeState == CUL::ThreeState::True ? true : false;
        }

        const auto rendererType = m_activeWindow->getCurrentRendererType();

        if( rendererType == LOGLW::RenderTypes::RendererType::DIRECTX_9 )
        {
#if defined( GAME_ENGINE_WINDOWS )
            m_renderDevice = new DeviceDX09();
#else
            CUL::Assert::simple( false, "NOTE IMPLEMENTED." );
#endif
        }
        else if( rendererType == LOGLW::RenderTypes::RendererType::DIRECTX_12 )
        {
#if defined( GAME_ENGINE_WINDOWS )
            m_renderDevice = new DeviceDX12();
#else
            CUL::Assert::simple( false, "NOTE IMPLEMENTED." );
#endif
        }
        else if( rendererType == LOGLW::RenderTypes::RendererType::VULKAN )
        {
#if VULKAN_ENABLED
            m_renderDevice = new DeviceVulkan();
#endif  // #if VULKAN_ENABLED
        }
        else
        {
            m_renderDevice = new DeviceOpenGL( forceLegacy );
            m_renderersVersions["OpenGL"] = m_renderDevice->getVersion();
        }

        loadDebugDraw();
        registerObjectForUtility();

        m_glContext = m_renderDevice->initContextVersion( m_activeWindow );
        m_logger->logInfo( "GameEngineConcrete::initialize(), OpenGL version: %s",
                           m_glContext.glVersion.getUtfChar() );

        m_debugSystem.reset( DebugSystemBase::create( m_renderDevice->getType() ) );

        params.SDLWindow = m_activeWindow->getSDLWindow();
        params.SDL_GL_Context = m_glContext.glContext;

        if( m_debugSystem )
        {
            m_debugSystem->init( params );
            m_debugSystem->addRenderCallback(
                [this]()
                {
                    renderInfo();
                } );
        }

        CUL::ThreeState drawDebugInfo =
            config ? config->getValue( "DRAW_DEBUG_INFO" ).toBool()
                   : CUL::ThreeState::Undetermined;

        toggleDrawDebugInfo( ( drawDebugInfo == CUL::ThreeState::True ||
                               drawDebugInfo == CUL::ThreeState::Undetermined )
                                 ? true
                                 : false );
    };
    {
        std::lock_guard<std::mutex> lock( m_initTasksMtx );
        m_initTasks.push( initTask );
    }

    m_renderFrameTimeManager = std::make_unique<FrameTimeManager>();
    m_asyncLogicFrameTimeManager = std::make_unique<FrameTimeManager>();

    setFpsLimit( 60.f );
    m_renderFrameTimeManager->setSamplesCount( 2048 );

    OnWindowsResize.addDelegate(
        [this]( std::uint32_t inWidth, std::uint32_t inHeight )
        {
            m_sdlW->getMainWindow()->onSetSize( inWidth, inHeight );
        } );

    m_asyncGameLoopThread = std::thread( &GameEngineConcrete::asyncGameLoop, this );
}

void GameEngineConcrete::asyncGameLoop()
{
    getCul()->getThreadUtils().setThreadName( "AsyncGameLoop" );

    auto timer = CUL::TimerFactory::getChronoTimer( m_logger );
    float startTime = timer->getElapsed().getMs();
    float currentTime = startTime;
    while( m_runGameLoop )
    {
        m_asyncLogicFrameTimeManager->startFrame();
        currentTime = timer->getElapsed().getMs();
        asyncGameLoopIteration( currentTime - startTime );
        startTime = currentTime;
        m_asyncLogicFrameTimeManager->endFrame();
    }
}

void GameEngineConcrete::asyncGameLoopIteration( float dt )
{
    LogicFrameDelegate.execute( dt );
}

void GameEngineConcrete::registerObjectForUtility()
{
    IUtilityUser::useUtility( m_renderDevice );
}

void GameEngineConcrete::loadDebugDraw()
{
    auto config = m_sdlW->getConfig();
    if( config )
    {
        const auto& drawDebug = m_sdlW->getConfig()->getValue( "DRAW_DEBUG" );
        drawDebugInfo( drawDebug == "true" );
    }
}

void GameEngineConcrete::startRenderingLoop()
{
    m_logger->log( "GameEngineConcrete::startRenderingLoop()..." );
    m_renderingLoopThread = std::thread( &GameEngineConcrete::mainThread, this );
    m_logger->log( "GameEngineConcrete::startRenderingLoop() Done." );
}

void GameEngineConcrete::stopRenderingLoop()
{
    m_runGameLoop = false;

    m_logger->log( "GameEngineConcrete::stopRenderingLoop()..." );

    m_runRenderLoop = false;

    if( m_asyncGameLoopThread.joinable() )
    {
        m_asyncGameLoopThread.join();
    }

    if( m_taskLoopThread.joinable() )
    {
        m_taskLoopThread.join();
    }

    if( m_renderingLoopThread.joinable() )
    {
        m_renderingLoopThread.join();
    }
    m_logger->log( "GameEngineConcrete::stopRenderingLoop() Done." );
}

void GameEngineConcrete::onInitialize( const EmptyFunctionCallback& callback )
{
    CUL::Assert::simple( m_hasBeenInitialized == false,
                         "Wrapper already initialized, no need in defining " );
    m_onInitializeCallback = callback;
}

void GameEngineConcrete::beforeFrame( const EmptyFunctionCallback& callback )
{
    m_onBeforeFrame = callback;
}

IImageLoader* GameEngineConcrete::getImageLoader()
{
    return m_imageLoader;
}

CUL::LOG::ILogger* GameEngineConcrete::getLoger()
{
    return m_logger;
}

IRenderDevice* GameEngineConcrete::getDevice()
{
    return m_renderDevice;
}

const Viewport& GameEngineConcrete::getViewport() const
{
    return m_viewport;
}

const ContextInfo& GameEngineConcrete::getContext() const
{
    return m_glContext;
}

Sprite* GameEngineConcrete::createSprite( const String& path, bool )
{
    auto sprite = new Sprite( nullptr, false );

    const CUL::FS::Path fsPath{ path };
    CUL::Assert::check( fsPath.exists(), "File %s, does not exist.", *path );
    sprite->LoadImage( fsPath, m_imageLoader );

    return sprite;
}

Sprite* GameEngineConcrete::createSprite( unsigned* data,
                                          unsigned width,
                                          unsigned height,
                                          bool )
{
    auto sprite = new Sprite( nullptr, false );
    auto textureId = m_renderDevice->generateTexture();
    sprite->LoadImage(
        (CUL::Graphics::DataType*)data, width, height, m_imageLoader, textureId );
    m_renderDevice->bindTexture( textureId );

    const auto& ii = sprite->getImageInfo();

    TextureInfo td;
    td.internalFormat = CUL::Graphics::PixelFormat::RGBA;
    td.dataFormat = CUL::Graphics::PixelFormat::RGBA;
    td.size.x = ii.size.width;
    td.size.y = ii.size.height;
    td.data = sprite->getData();
    m_renderDevice->setTextureData( textureId, td );

    m_renderDevice->setTextureParameter(
        textureId, TextureParameters::MAG_FILTER, TextureFilterType::LINEAR );
    m_renderDevice->setTextureParameter(
        textureId, TextureParameters::MIN_FILTER, TextureFilterType::LINEAR );

    m_renderDevice->bindTexture( 0 );

    return sprite;
}

void GameEngineConcrete::removeObject( IObject* object )
{
    if( object )
    {
        removeObjectToRender( object );
    }
}

void GameEngineConcrete::mainThread()
{
    getCul()->getThreadUtils().setThreadName( "RenderThread" );

    initialize();

    m_logger->log( "GameEngineConcrete::start task thread()..." );
    m_taskLoopThread = std::thread( &GameEngineConcrete::taskThread, this );
    m_logger->log( "GameEngineConcrete::start task thread()... Done." );

    renderLoop();

    m_debugSystem.reset();

    release();
}

void GameEngineConcrete::taskThread()
{
    while( m_runRenderLoop )
    {
        /* code */
    }
}

void GameEngineConcrete::renderLoop()
{
    if( m_onInitializeCallback )
    {
        m_onInitializeCallback();
    }

    while( m_runRenderLoop )
    {
        ProfilerScope( "GameEngineConcrete::renderLoop" );

        m_renderFrameTimeManager->startFrame();
        runPreRenderTasks();
        renderFrame();
        runPostRenderTasks();
        m_renderFrameTimeManager->endFrame();
        FrameEnd;
    }

    size_t objectToRenderLeft = m_objectsToRender.size();
    while( objectToRenderLeft != 0 )
    {
        auto it = m_objectsToRender.begin();
        IRenderable* renderable = *it;
        delete renderable;
        objectToRenderLeft = m_objectsToRender.size();
    }

    releaseResources();
}

void GameEngineConcrete::initialize()
{
    IGameEngine::initialize();

    m_logger->log( "GameEngineConcrete::initialize()..." );

    const auto& winSize = m_activeWindow->getSize();
    const float aspectRatio =
        static_cast<float>( winSize.W ) / static_cast<float>( winSize.H );
    getCamera().setAspectRatio( aspectRatio );

    m_sdlW->registerSDLEventObserver( this );

    setupProjectionData( winSize.W, winSize.H );

    m_viewport.pos.setXY( 0, 0 );
    m_viewport.size.setSize( winSize.W, winSize.H );

    m_backgroundColor.setAlphaF( 0.0 );
    setBackgroundColor( m_backgroundColor );

    // showExtensions();

    getDevice()->toggleDebugOutput( true );

    m_hasBeenInitialized = true;
    m_logger->log( "GameEngineConcrete::initialize() Done." );
}

IUIService& GameEngineConcrete::getUIService()
{
    return m_uiService;
}

void GameEngineConcrete::showExtensions()
{
    auto extensionList = m_renderDevice->listExtensions();
    for( const auto& extension : extensionList )
    {
        m_logger->log( "Extension: " + extension );
    }

    m_logger->log( "Extension count: " + std::to_string( extensionList.size() ) );
}

void GameEngineConcrete::setupProjectionData( uint16_t /*width*/, uint16_t /*height*/ )
{
}

void GameEngineConcrete::renderFrame()
{
    ProfilerScope( "GameEngineConcrete::renderFrame" );

    m_renderDevice->prepareFrame();

    if( m_clearEveryFrame )
    {
        static ColorS white{ 1.f, 1.f, 1.f, 0.f };
        m_renderDevice->clearColorAndDepthBuffer();
        m_renderDevice->clearColorTo( white );
    }

    m_renderDevice->setDepthTest( getCamera().getDepthTestIsEnabled() );

    if( getCamera().getProjectionChanged() )
    {
        // changeProjectionType();
        // getCamera().toggleProjectionChanged( false );
    }

    if( m_onBeforeFrame )
    {
        m_onBeforeFrame();
    }

    if( m_viewportChanged )
    {
        m_renderDevice->setViewport( m_viewport );
        m_viewportChanged = false;
    }

    ITextureFrameBuffer* fbo = getFrameBuffer();

    if( fbo )
    {
        fbo->beginCapture();
    }

    renderObjects();

    if( fbo )
    {
        fbo->endCapture();
        fbo->drawCapture();
    }

    if( !m_renderDevice->isLegacy() )
    {
        m_renderDevice->bindBuffer( BufferTypes::ARRAY_BUFFER, 0u );
        m_renderDevice->bindBuffer( BufferTypes::VERTEX_ARRAY, 0u );
    }

    if( m_debugSystem.get() && m_enableDebugDraw )
    {
        m_debugSystem->frame();
    }

    finishFrame();
}

void drawObjects( std::set<IObject*>& shownList,
                  IObject* currentObject,
                  const String& name );

#if _MSC_VER
    #pragma warning( push )
    #pragma warning( disable : 4061 )
#endif
void GameEngineConcrete::renderInfo()
{
    ProfilerScope( "GameEngineConcrete::renderInfo" );

    float debugInfoWidth{ 0.f };
    float debugInfoHeight{ 0.f };
    if( getDrawDebugInfo() )
    {
        String name = "INFO LOG";
        ImGui::Begin( *name,
                      nullptr,
                      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                          ImGuiWindowFlags_NoTitleBar );
        ImGui::SetWindowPos( { 0, 0 } );

        const auto& winSize = m_activeWindow->getSize();
        debugInfoWidth = (float)winSize.W * 0.42f;
        debugInfoWidth = (float)winSize.H * 1.f;
        ImGui::SetNextWindowSize( { debugInfoWidth, debugInfoWidth } );

        ImGui::Text( "Legacy: %s", CUL::StringUtil::fromBool( getDevice()->isLegacy() ) );
        ImGui::Text( "Renderer: %s", *getDevice()->getName() );

        float gputTotal = getGPUTotalAvailableMemoryKb();
        gputTotal /= 1024;

        float gpuCurrent = getGPUCurrentAvailableMemoryKb();
        gpuCurrent /= 1024;

        ImGui::Text( "GPU USAGE:" );
        const String val =
            String::createFromPrintf( "%f MB/%f MB", gpuCurrent, gputTotal );
        ImGui::ProgressBar( gpuCurrent / gputTotal, ImVec2( 0.f, 0.f ), *val );

        auto res = false;
        {
            static bool isPerspective =
                getCamera().getProjectionType() == LOGLW::ProjectionType::PERSPECTIVE;
            res = ImGui::Checkbox( "Projection is Perspective", &isPerspective );
            if( res )
            {
                getCamera().setProjectionType( isPerspective
                                                   ? LOGLW::ProjectionType::PERSPECTIVE
                                                   : LOGLW::ProjectionType::ORTO );
                getCamera().toggleProjectionChanged( true );
            }
        }

        // ImGui::Checkbox( "Depth test", &m_projectionData.m_depthTest.getRef() );
        // m_projectionData.m_depthTest.runIfChanged();
        String text;
        {
            ImGui::Text( "Aspect Ratio: %f", getCamera().getAspectRatio() );
            ImGui::Text( "FOV-Y: %f", getCamera().getFov() );

            const auto& mData = m_sdlW->getMouseData();
            ImGui::Text( "Mouse %d, %d", mData.getX(), mData.getY() );
        }
        {
            static float zNear = getCamera().getZnear();
            res = ImGui::SliderFloat( "Z-near", &zNear, -4.f, 8.f );
            if( res )
            {
                getCamera().setZNear( zNear );
            }
        }

        {
            static float zFar = getCamera().getZfar();
            res = ImGui::SliderFloat( "Z-far", &zFar, 0.f, 64.f );
            if( res )
            {
                getCamera().setZfar( zFar );
            }
        }

        {
            bool isSpherical = getCamera().getCameraMode() == LOGLW::CameraMode::Spherical;
            res = ImGui::Checkbox( "Camera spherical mode", &isSpherical );
            if( res )
            {
                getCamera().setCameraMode( isSpherical ? LOGLW::CameraMode::Spherical
                                                       : LOGLW::CameraMode::Free );
            }
        }

        constexpr float slidermaxVal = 255.f;
        {
            glm::vec3 centerCamera = getCamera().getCenter();
            res = ImGui::SliderFloat3( "Center (x,y,z)", &centerCamera.x, -slidermaxVal, slidermaxVal );
            if( res )
            {
                getCamera().setCenter( centerCamera );
            }
        }

        if( getCamera().getCameraMode() == LOGLW::CameraMode::Spherical )
        {
            float radius = getCamera().getSphericalRadius();
            res = ImGui::SliderFloat( "Spherical radius", &radius, 0.1f, slidermaxVal );
            if( res )
            {
                getCamera().setSphericalRadius( radius );
            }

            float theta = getCamera().getSphericalTheta();
            res = ImGui::SliderFloat( "Spherical theta (rad)", &theta, 0.f,
                                      CUL::MATH::SphericalCoord<float>::TwoPi );
            if( res )
            {
                getCamera().setSphericalTheta( theta );
            }

            float phi = getCamera().getSphericalPhi();
            res = ImGui::SliderFloat( "Spherical phi (rad)", &phi, 0.f,
                                      CUL::MATH::Constants<float>::Pi );
            if( res )
            {
                getCamera().setSphericalPhi( phi );
            }

            const glm::vec3& eye = getCamera().getEye();
            ImGui::Text( "Eye (from spherical): %f, %f, %f", eye.x, eye.y, eye.z );
        }
        else
        {
            glm::vec3 eye = getCamera().getEye();
            res = ImGui::SliderFloat( "Eye-X", &eye.x, -slidermaxVal, slidermaxVal );
            if( res )
            {
                getCamera().setEyePos( eye );
            }

            eye = getCamera().getEye();
            res = ImGui::SliderFloat( "Eye-Y", &eye.y, -slidermaxVal, slidermaxVal );
            if( res )
            {
                getCamera().setEyePos( eye );
            }

            eye = getCamera().getEye();
            res = ImGui::SliderFloat( "Eye-Z", &eye.z, -slidermaxVal, slidermaxVal );
            if( res )
            {
                getCamera().setEyePos( eye );
            }
        }

        ImGui::Text( "Left: %f", getCamera().getLeft() );
        ImGui::Text( "Right: %f", getCamera().getRight() );
        ImGui::Text( "Top: %f", getCamera().getTop() );
        ImGui::Text( "Bottom: %f", getCamera().getBottom() );

        ImGui::Text( "FPS (Imgui): %4.2f", ImGui::GetIO().Framerate );
        ImGui::Text( "FrameTime: %4.2f ms", 1000.f / ImGui::GetIO().Framerate );

        ImGui::Text( "Average frame ms: %f",
                     m_renderFrameTimeManager->geAvgFrameTimeMS() );
        ImGui::Text( "Target frame ms: %f",
                     m_renderFrameTimeManager->getTargetFrameTimeMS() );
        ImGui::Text( "Average FPS: %f", m_renderFrameTimeManager->getAvgFPS() );

        drawObjectsInfo( debugInfoWidth, debugInfoHeight );
    }
    guiFrameDelegate.execute( debugInfoWidth, debugInfoWidth );
}

#if _MSC_VER
    #pragma warning( pop )
#endif

bool GameEngineConcrete::drawObjectsInfo( float& width, float& high )
{
    const auto& winSize = m_activeWindow->getSize();

    if( ImGui::TreeNode( "Objects" ) )
    {
        std::set<IObject*> shownList;

        for( IRenderable* renderable : m_objectsToRender )
        {
            IObject* object = renderable->getObject()->getOuter();
            if( object )
            {
                drawObjects( shownList, object, object->getName() );
            }
        }

        ImGui::TreePop();
    }

    ImGui::End();

    {
        std::lock_guard<std::mutex> locker( m_guiTasksMtx );
        while( false == m_guiTasks.empty() )
        {
            auto task = m_guiTasks.front();
            task();
            m_guiTasks.pop();
        }
    }

    return true;
}

void GameEngineConcrete::drawObjects( std::set<IObject*>& shownList,
                                      IObject* currentObject,
                                      const String& name )
{
    if( shownList.find( currentObject ) != shownList.end() )
    {
        return;
    }

    if( name.empty() )
    {
        CUL::Assert::simple( false,
                             "GameEngineConcrete::drawObjects: object has no name." );
    }

    constexpr std::size_t stringBufferLength{ 32u };
    static char stringBuffer[stringBufferLength];

    if( ImGui::TreeNode( *name ) )
    {
        ImGui::Text( "Name: %s", *name );

        std::vector<LOGLW::IComponent*> objectComps = currentObject->getComponents();
        for( LOGLW::IComponent* currentComponent : objectComps )
        {
            if( ImGui::TreeNode( *currentComponent->getName() ) )
            {
#if !CUL_RELEASE && !CUL_RELWITHDEBINFO
                currentComponent->drawDebug();
#endif  // #if !CUL_RELEASE && !CUL_RELWITHDEBINFO
                ImGui::TreePop();
            }
        }

        Sprite* spriteObject = dynamic_cast<Sprite*>( currentObject );

        if( spriteObject )
        {
            drawSpriteData( spriteObject );
        }

        constexpr std::size_t labelBufferLength{ 32u };
        static char labelBuffer[labelBufferLength];

        String fString;

        if( ShaderProgram* shaderProgram = currentObject->getProgram() )
        {
            if( shaderProgram->getIsLinked() )
            {
                if( ImGui::TreeNode( "Uniforms" ) )
                {
                    const std::vector<String> uniformNames =
                        shaderProgram->getUniformsNames();
                    for( const String& uniformName : uniformNames )
                    {
                        const auto& uniformVal =
                            shaderProgram->getUniformValue( uniformName );
                        ImGui::Text( "ID: %d, Name: %s, Type: %s",
                                     uniformVal.Id,
                                     *uniformVal.Name,
                                     *uniformVal.TypeName );
                        if( uniformVal.Type == LOGLW::DataType::FLOAT )
                        {
                            ImGui::SameLine();
                            ImGui::Text( "val: %f", std::get<float>( uniformVal.Value ) );
                        }
                        if( uniformVal.Type == LOGLW::DataType::FLOAT_VEC3 )
                        {
                            glm::vec3 value = std::get<glm::vec3>( uniformVal.Value );

                            auto ManagerValue =
                                [&fString, shaderProgram]( float& inOutValue,
                                                           const String& uniformName )
                            {
                                bool changed{ false };

                                sprintf( stringBuffer, "%f", inOutValue );

                                ImGui::PushItemWidth( -1 );

                                if( ImGui::InputText(
                                        *uniformName, stringBuffer, stringBufferLength ) )
                                {
                                    fString = stringBuffer;
                                    if( fString.isFloat() )
                                    {
                                        inOutValue = fString.toFloat();
                                        changed = true;
                                        // shaderProgram->setUniform( uniformName,
                                        // currentValue );
                                    }
                                }
                                else
                                {
                                    changed = false;
                                }

                                ImGui::PopItemWidth();
                                return changed;
                            };

                            bool hasValueChanged{ false };
                            hasValueChanged |=
                                ManagerValue( value.x, uniformVal.Name + String( ".x" ) );
                            hasValueChanged |=
                                ManagerValue( value.y, uniformVal.Name + String( ".y" ) );
                            hasValueChanged |=
                                ManagerValue( value.z, uniformVal.Name + String( ".z" ) );

                            if( hasValueChanged )
                            {
                                shaderProgram->setUniform(
                                    EExecuteType::Now, uniformName, value );
                            }
                        }
                        else if( uniformVal.Type == LOGLW::DataType::FLOAT_VEC4 )
                        {
                            glm::vec4 value = std::get<glm::vec4>( uniformVal.Value );

                            auto ManagerValue =
                                [&fString, shaderProgram]( float& inOutValue,
                                                           const String& uniformName )
                            {
                                bool changed{ false };

                                sprintf( stringBuffer, "%f", inOutValue );

                                ImGui::PushItemWidth( -1 );

                                if( ImGui::InputText(
                                        *uniformName, stringBuffer, stringBufferLength ) )
                                {
                                    fString = stringBuffer;
                                    if( fString.isFloat() )
                                    {
                                        inOutValue = fString.toFloat();
                                        changed = true;
                                        // shaderProgram->setUniform( uniformName,
                                        // currentValue );
                                    }
                                }
                                else
                                {
                                    changed = false;
                                }

                                ImGui::PopItemWidth();
                                return changed;
                            };

                            bool hasValueChanged{ false };
                            hasValueChanged |=
                                ManagerValue( value.x, uniformVal.Name + String( ".x" ) );
                            hasValueChanged |=
                                ManagerValue( value.y, uniformVal.Name + String( ".y" ) );
                            hasValueChanged |=
                                ManagerValue( value.z, uniformVal.Name + String( ".z" ) );
                            hasValueChanged |=
                                ManagerValue( value.w, uniformVal.Name + String( ".w" ) );

                            if( hasValueChanged )
                            {
                                shaderProgram->setUniform(
                                    EExecuteType::Now, uniformName, value );
                            }
                        }
                        else if( uniformVal.Type == LOGLW::DataType::FLOAT_MAT4 )
                        {
                            glm::mat4 currentValue =
                                std::get<glm::mat4>( uniformVal.Value );
                            constexpr std::size_t bufferSize{ 32 };
                            char tableName[bufferSize];
                            snprintf( tableName,
                                      bufferSize,
                                      "## %s - %s",
                                      *shaderProgram->getName(),
                                      *uniformName );

                            static ImGuiTableFlags flags =
                                ImGuiTableFlags_SizingStretchSame |
                                ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersOuter |
                                ImGuiTableFlags_BordersV |
                                ImGuiTableFlags_ContextMenuInBody;
                            if( ImGui::BeginTable( tableName, 4, flags ) )
                            {
                                for( std::int32_t row = 0; row < 4; ++row )
                                {
                                    ImGui::TableNextRow();
                                    for( std::int32_t column = 0; column < 4; ++column )
                                    {
                                        ImGui::TableSetColumnIndex( column );
                                        float& f0 = currentValue[row][column];
                                        fString.fromFloat( f0 );
                                        constexpr std::size_t buffSize{ 32u };
                                        char buff[buffSize];
                                        strcpy( buff, *fString );
                                        ImGui::PushItemWidth( -1 );

                                        snprintf( labelBuffer,
                                                  buffSize,
                                                  "## r %d c %d",
                                                  row,
                                                  column );
                                        if( ImGui::InputText(
                                                labelBuffer, buff, buffSize ) )
                                        {
                                            fString = buff;
                                            if( fString.isFloat() )
                                            {
                                                f0 = fString.toFloat();
                                                shaderProgram->setUniform(
                                                    EExecuteType::Now,
                                                    uniformName,
                                                    currentValue );
                                            }
                                        }
                                        ImGui::PopItemWidth();
                                    }
                                }
                                ImGui::EndTable();
                            }
                        }
                        else if( uniformVal.Type == LOGLW::DataType::SAMPLER_2D )
                        {
                            ImGui::SameLine();
                            ImGui::Text( "val: %d",
                                         std::get<std::int32_t>( uniformVal.Value ) );
                        }
                    }
                    ImGui::TreePop();
                }
            }
        }

        VertexArray* vao = currentObject->getVao();
        if( vao && ImGui::TreeNode( "Input Data" ) )
        {
            const std::size_t i{ 0u };
            LOGLW::VertexData& vertexData = vao->getVertexBuffer( i )->getData();
            const char* primitiveType =
                LOGLW::BasicTypes::toChar( vertexData.primitiveType );
            ImGui::Text( "Primitive type: %s", primitiveType );
            ImGui::Text( "VAO: %d, %s", vertexData.VAO, *vao->getName() );
            ImGui::Text( "VBO: %d", vertexData.VBO );

            for( LOGLW::AttributeMeta& meta : vertexData.Attributes )
            {
                constexpr std::size_t bufferSize{ 256u };
                char attNameStr[bufferSize];
                snprintf( attNameStr, bufferSize, "Attribute: %d", meta.Index );

                if( ImGui::TreeNode( attNameStr ) )
                {
                    const std::int32_t dataTypSizeB = static_cast<std::int32_t>(
                        LOGLW::BasicTypes::getSize( meta.Type ) );
                    // OpenGL: stride 0 means tightly packed (Size * sizeof(Type)).
                    const std::int32_t effectiveStrideBytes =
                        meta.StrideBytes != 0
                            ? meta.StrideBytes
                            : meta.Size * dataTypSizeB;
                    const std::int32_t strideElCount =
                        dataTypSizeB > 0 ? effectiveStrideBytes / dataTypSizeB : 0;

                    constexpr std::size_t textSize{ 16u };
                    char textInput[textSize];
                    snprintf( textInput, textSize, *meta.Name );
                    if( ImGui::InputText( "Name", textInput, textSize ) )
                    {
                        meta.Name = textInput;
                    }

                    ImGui::Text( "Index: %d", meta.Index );
                    ImGui::Text( "Size: %d", meta.Size );
                    const char* typeName = LOGLW::BasicTypes::toChar( meta.Type );
                    ImGui::Text( "Data type: %s", typeName );
                    ImGui::Text( "Normalized: %s", meta.Normalized ? "true" : "false" );
                    ImGui::Text( "Stride: %d (%d * %s)",
                                 meta.StrideBytes,
                                 strideElCount,
                                 LOGLW::BasicTypes::toChar( meta.Type ) );

                    std::int32_t columnCount = meta.Size;
                    std::int32_t rowsCount =
                        strideElCount > 0
                            ? static_cast<std::int32_t>(
                                  vertexData.Data.getElementCount() ) /
                                  strideElCount
                            : 0;

                    static ImGuiTableFlags flags =
                        ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_Resizable |
                        ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersV |
                        ImGuiTableFlags_ContextMenuInBody;

                    if( columnCount > 0 && ImGui::BeginTable( "Data", columnCount, flags ) )
                    {
                        std::uintptr_t offset =
                            reinterpret_cast<std::uintptr_t>( meta.DataOffset );
                        std::uintptr_t dataVal =
                            reinterpret_cast<std::uintptr_t>( vertexData.Data.getData() );

                        for( std::int32_t row = 0; row < rowsCount; ++row )
                        {
                            ImGui::TableNextRow();
                            for( std::int32_t column = 0; column < columnCount; ++column )
                            {
                                std::uintptr_t current =
                                    dataVal + row * effectiveStrideBytes + offset +
                                    column * dataTypSizeB;
                                float* currentValueF =
                                    reinterpret_cast<float*>( current );
                                // currentValue = firstValue + + column + ( meta.Stride /
                                // dataTypSizeB );
                                float someFloat1{ 1.f };
                                float someFloat0{ 0.f };
                                float* someFloatAdd0 = &someFloat0;
                                (void*)someFloatAdd0;
                                float* someFloatAdd1 = &someFloat1;
                                (void*)someFloatAdd1;

                                constexpr std::size_t floatSize = sizeof( float );
                                (int)floatSize;

                                ImGui::TableSetColumnIndex( column );
                                // ImGui::Text( "%f", *currentValueF );
                                constexpr std::size_t bufferSize{ 32u };
                                char labelVal[bufferSize];
                                snprintf(
                                    labelVal, bufferSize, "val [ %d, %d ]", row, column );
                                if( ImGui::InputFloat(
                                        labelVal, currentValueF, 0.01f, 1.0f, "%4.4f" ) )
                                {
                                    // m_engine.getLoger()->log( "Clicked!" );
                                }
                            }
                        }
                        ImGui::EndTable();
                    }

                    (unsigned)columnCount;
                    (unsigned)rowsCount;

                    ImGui::TreePop();
                }
            }

            if( ImGui::Button( "Update vertex data." ) )
            {
                vao->updateVertexData( 0u );
            }

            ImGui::TreePop();
        }

        shownList.insert( currentObject );

        const std::set<IObject*>& children = currentObject->getChildren();
        if( children.empty() == false )
        {
            std::int32_t i{ 0 };
            for( IObject* child : children )
            {
                drawObjects( shownList, child, child->getName() );
            }
        }
        ImGui::TreePop();
    }
}

void GameEngineConcrete::drawSpriteData( Sprite* inSprite )
{
    if( ImGui::TreeNode( "UV" ) )
    {
        constexpr std::size_t labelBufferLength{ 32u };
        static char labelBuffer[labelBufferLength];

        auto uvList = inSprite->getUV();
        std::size_t i{ 0u };
        for( UV& uv : uvList )
        {
            sprintf( labelBuffer, "##_uv_%d", i );
            float values[2];
            values[0] = uv.X;
            values[1] = uv.Y;
            if( ImGui::InputFloat2( labelBuffer, values ) )
            {
                uv.X = values[0];
                uv.Y = values[1];

                inSprite->setUV( uv, i );
            }
            ++i;
        }

        ImGui::TreePop();
    }
}

bool GameEngineConcrete::drawValues( glm::vec3& inOutValue, const String& inName )
{
    ImGui::Text( "%s", *inName );

    bool changed{ false };

    constexpr std::size_t stringBufferLength{ 32u };

    constexpr std::size_t labelBufferLength{ 32u };
    static char labelBuffer[labelBufferLength];

    sprintf( labelBuffer, "##%s-xyz", *inName );

    ImGuiInputTextFlags flags{ 0 };
    changed = ImGui::InputFloat3( labelBuffer, &inOutValue.x, "%4.4f", flags );

    sprintf( labelBuffer, "##%s-s", *inName );

    constexpr float epsilon{ 0.00001 };
    if( CUL::MATH::Utils::equals( inOutValue.x, inOutValue.y, epsilon ) &&
        CUL::MATH::Utils::equals( inOutValue.x, inOutValue.z, epsilon ) )
    {
        float valueAsOne = inOutValue.x;
        changed = ImGui::InputFloat( labelBuffer, &valueAsOne );
        if( changed )
        {
            inOutValue.x = inOutValue.y = inOutValue.z = valueAsOne;
        }
    }

    return changed;
}

void GameEngineConcrete::prepareProjection()
{
}

void GameEngineConcrete::changeProjectionType()
{
    m_renderDevice->resetMatrixToIdentity( MatrixTypes::PROJECTION );

    if( ProjectionType::ORTO == getCamera().getProjectionType() )
    {
        m_renderDevice->setOrthogonalPerspective( getCamera() );
    }
    else if( ProjectionType::PERSPECTIVE == getCamera().getProjectionType() )
    {
        m_renderDevice->setPerspectiveProjection( getCamera() );
    }
    m_renderDevice->resetMatrixToIdentity( MatrixTypes::MODELVIEW );
    m_renderDevice->lookAt( getCamera() );
    m_renderDevice->setDepthTest( getCamera().getDepthTestIsEnabled() );
}

void GameEngineConcrete::setEyePos( const glm::vec3& pos )
{
    getCamera().setEyePos( pos );
}

void GameEngineConcrete::renderObjects()
{
    ProfilerScope( "GameEngineConcrete::renderObjects" );

    std::lock_guard<std::mutex> lockGuard( m_objectsToRenderMtx );
    for( IRenderable* renderableObject : m_objectsToRender )
    {
        renderableObject->render();
    }
}

void GameEngineConcrete::finishFrame()
{
    ProfilerScope( "GameEngineConcrete::finishFrame" );

    m_renderDevice->finishFrame();

    if( m_updateBuffers )
    {
        m_activeWindow->updateScreenBuffers();
    }
}

void GameEngineConcrete::setViewport( const Viewport& viewport, const bool instant )
{
    if( m_viewport != viewport )
    {
        m_viewport = viewport;
        if( false == instant )
        {
            m_viewportChanged = true;
        }
        else
        {
            m_renderDevice->setViewport( m_viewport );
        }
    }
}

void GameEngineConcrete::setBackgroundColor( const ColorS& color )
{
    m_renderDevice->clearColorTo( color );
    m_backgroundColor = color;
}

void GameEngineConcrete::release()
{
    m_logger->log( "GameEngineConcrete::release()..." );

    m_sdlW->unRegisterSDLEventObserver( this );
    getMainWindow()->destroyContext( m_glContext.glContext );
    m_glContext.glContext = nullptr;

    m_logger->log( "GameEngineConcrete::release()... Done." );
}

void GameEngineConcrete::drawQuad( const bool )
{
}

void GameEngineConcrete::clearModelViewEveryFrame( const bool enable )
{
    m_clearModelView = enable;
}

CUL::GUTILS::IConfigFile* GameEngineConcrete::getConfig()
{
    CUL::Assert::simple( m_sdlW != nullptr, "No proper SDL2 pointer initialized." );
    return m_sdlW->getConfig();
}

void GameEngineConcrete::drawDebugInfo( const bool enable )
{
    m_enableDebugDraw = enable;

    m_sdlW->getMainWindow()->toggleFpsCounter( enable );
}

IDebugOverlay* GameEngineConcrete::getDebugOverlay()
{
    return this;
}

void GameEngineConcrete::handleEvent( const SDL_Event& event )
{
    if( m_debugSystem )
    {
        ImGui_ImplSDL2_ProcessEvent( &event );
    }
}

void GameEngineConcrete::runEventLoop()
{
    m_sdlW->runEventLoop();
}

void GameEngineConcrete::stopEventLoop()
{
    m_sdlW->stopEventLoop();
}

LOGLW::IWindow* GameEngineConcrete::getMainWindow()
{
    return m_sdlW->getMainWindow();
}

ITextureFactory* GameEngineConcrete::getTextureFactory()
{
    return this;
}

ITexture* GameEngineConcrete::createTexture( const CUL::FS::Path& path, const bool )
{
    // auto image = m_sdlW->getCul()->getImageLoader()->loadImage( path, rgba );
    auto textureConcrete =
        new TextureConcrete( getDevice(), m_sdlW->getCul()->getImageLoader(), path );
    return textureConcrete;
}

// LOGLW::IMouseObservable
void GameEngineConcrete::addMouseEventCallback(
    const LOGLW::IMouseObservable::MouseCallback& callback )
{
    m_sdlW->addMouseEventCallback( callback );
}

void GameEngineConcrete::registerMouseEventListener( LOGLW::IMouseObserver* observer )
{
    m_sdlW->registerMouseEventListener( observer );
}

void GameEngineConcrete::unregisterMouseEventListener( LOGLW::IMouseObserver* observer )
{
    m_sdlW->unregisterMouseEventListener( observer );
}

LOGLW::MouseData& GameEngineConcrete::getMouseData()
{
    return m_sdlW->getMouseData();
}

// LOGLW::IKeyboardObservable
void GameEngineConcrete::registerKeyboardEventCallback(
    const std::function<void( const LOGLW::KeyboardState& keyboardState )>& callback )
{
    m_sdlW->registerKeyboardEventCallback( callback );
}

void GameEngineConcrete::registerKeyboardEventListener(
    LOGLW::IKeyboardObserver* observer )
{
    m_sdlW->registerKeyboardEventListener( observer );
}

void GameEngineConcrete::unregisterKeyboardEventListener(
    LOGLW::IKeyboardObserver* observer )
{
    m_sdlW->unregisterKeyboardEventListener( observer );
}

bool GameEngineConcrete::isKeyUp( const String& keyName ) const
{
    return m_sdlW->isKeyUp( keyName );
}

void GameEngineConcrete::registerWindowEventCallback(
    const LOGLW::WindowCallback& callback )
{
    m_sdlW->registerWindowEventCallback( callback );
}

void GameEngineConcrete::registerWindowEventListener(
    LOGLW::IWindowEventObserver* observer )
{
    m_sdlW->registerWindowEventListener( observer );
}

CUL::CULInterface* GameEngineConcrete::getCul()
{
    return m_sdlW->getCul();
}

void GameEngineConcrete::setFpsLimit( float maxFps )
{
    m_renderFrameTimeManager->setTargetFPS( maxFps );
}

float GameEngineConcrete::getFpsLimit() const
{
    return m_renderFrameTimeManager->getTargetFPS();
}

void GameEngineConcrete::runPreRenderTasks()
{
    ProfilerScope( "GameEngineConcrete::runPreRenderTasks" );

    std::lock_guard<std::mutex> lock( m_preRenderTasksMtx );
    while( !m_preRenderTasks.empty() )
    {
        auto task = m_preRenderTasks.top();
        m_preRenderTasks.pop();
        task();
    }
}

void GameEngineConcrete::runPostRenderTasks()
{
    ProfilerScope( "GameEngineConcrete::runPostRenderTasks" );

    std::lock_guard<std::mutex> lock( m_postRenderTasksMtx );
    while( !m_postRenderTasks.empty() )
    {
        auto task = m_postRenderTasks.top();
        m_postRenderTasks.pop();
        task();
    }
}

ISceneStore& GameEngineConcrete::getSceneStore()
{
    return m_sceneStore;
}

GameEngineConcrete::~GameEngineConcrete()
{
    m_logger->log( "GameEngineConcrete::~GameEngineConcrete()..." );

    m_logger->log( "GameEngineConcrete::~GameEngineConcrete() Done." );
}
