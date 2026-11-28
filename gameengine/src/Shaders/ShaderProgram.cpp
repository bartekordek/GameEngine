#include "gameengine/Shaders/ShaderProgram.hpp"
#include "gameengine/ExecuteType.hpp"
#include "gameengine/IRenderDevice.hpp"
#include "gameengine/IGameEngine.hpp"
#include "gameengine/Shaders/ShaderUnit.hpp"

#include "RunOnRenderThread.hpp"

#include "CUL/CULInterface.hpp"
#include "CUL/Threading/ThreadUtil.hpp"
#include "CUL/GenericUtils/SimpleAssert.hpp"
#include "CUL/Filesystem/FileFactory.hpp"

#include "CUL/ObjectRegistry.hpp"

#include "CUL/STL_IMPORTS/STD_atomic.hpp"
#include "CUL/Profiling/Profiler.hpp"

namespace LOGLW
{
const String& ShaderData::getHash() const
{
    if( m_hash.empty() )
    {
        const String concatenatedNames = String::createFromPrintf(
            "%s_%s_%s",
            ShaderName.empty() ? "NoName" : ShaderName.getUtfChar(),
            VertexShader.empty() ? "NoVertexShader" : VertexShader.getUtfChar(),
            FragmentShader.empty() ? "NoFragmentShader" : FragmentShader.getUtfChar() );
        m_hash = concatenatedNames.calculateMD5();
    }
    return m_hash;
}

ShaderProgram::ShaderProgram() : m_engine( *IGameEngine::getInstance() )
{
    create();
}

void ShaderProgram::createFrom( EExecuteType inEt, const ShaderData& inShaderData )
{
    if( inEt == EExecuteType::Now )
    {
        createFromImpl( EExecuteType::Now, inShaderData );
    }
    else if( inEt == EExecuteType::WaitForCompletion )
    {
        RunOnRenderThread::getInstance().RunWaitForResult(
            [this, &inShaderData]()
            {
                createFromImpl( EExecuteType::Now, inShaderData );
            } );
    }
    else if( inEt == EExecuteType::ExecuteOnRenderThread )
    {
        m_tasks.addTask(
            [this, inShaderData]()
            {
                createFromImpl( EExecuteType::Now, inShaderData );
            } );
    }
}

void ShaderProgram::createFromImpl( EExecuteType inEt, const ShaderData& inShaderData )
{
    releaseShaderUnits();

    compileShader( inEt, inShaderData.FragmentShader );
    compileShader( inEt, inShaderData.VertexShader );
    link( inEt );
    validate();
}

void ShaderProgram::onNameChange( const String& newName )
{
    CUL::IName::onNameChange( newName );
    m_tasks.addTask(
        [this, newName]()
        {
            getDevice()->setObjectName(
                EObjectType::PROGRAM, m_shaderProgramId, newName );
        } );
}

void ShaderProgram::compileLinkValidate( EExecuteType /*inEt*/ )
{
    // TODO:
    // RunOnRenderThread::getInstance().Run(
    //     [this]()
    //     {
    //         //TODO
    //     } );
}

void ShaderProgram::reCompileWholeShader( EExecuteType inEt )
{
    if( inEt == EExecuteType::WaitForCompletion )
    {
        RunOnRenderThread::getInstance().Run(
            [this, inEt]()
            {
                reCompileWholeShaderImpl( inEt );
            } );
    }
    else if( inEt == EExecuteType::None )
    {
        reCompileWholeShaderImpl( inEt );
    }
}

void ShaderProgram::reCompileWholeShaderImpl( EExecuteType inEt )
{
    std::vector<String> shadersPaths( m_shaders.size() );
    std::size_t shaderIndex{ 0 };
    for( const auto& [shaderType, shaderInfo] : m_shaders )
    {
        shadersPaths[shaderIndex++] = shaderInfo.Path;
    }

    releaseShaderUnits();

    for( const String& path : shadersPaths )
    {
        compileShader( inEt, path );
    }
    link( inEt );
}

void ShaderProgram::releaseShaderUnits()
{
    for( auto& [shaderType, si] : m_shaders )
    {
        if( si.SU )
        {
            detachShader( EExecuteType::Now, si.SU->ID );
            getDevice()->deleteShaderUnit( si.SU );
            si.SU = nullptr;
        }
    }
    m_shaders.clear();
}

SCompilationResult ShaderProgram::reCompileShader( EExecuteType inEt,
                                                   const String& shaderPathString )
{
    return reCompileShader( inEt, shaderPathString, true );
}

SCompilationResult ShaderProgram::reCompileShader( EExecuteType inEt,
                                                   const String& shaderPathString,
                                                   bool assertOnErrors )
{
    SCompilationResult result;

    if( inEt == EExecuteType::WaitForCompletion )
    {
        RunOnRenderThread::getInstance().RunWaitForResult(
            [this, inEt, &shaderPathString, &result, assertOnErrors]()
            {
                result = reCompileShaderImpl( inEt, shaderPathString, assertOnErrors );
            } );
    }
    else if( inEt == EExecuteType::ExecuteOnRenderThread )
    {
        m_tasks.addTask(
            [this, inEt, shaderPathString, assertOnErrors]()
            {
                String errorMessage;
                reCompileShaderImpl( inEt, shaderPathString, assertOnErrors );
            } );
        result.State = EShaderUnitState::WaitingForResult;
    }
    else
    {
        result = reCompileShaderImpl( inEt, shaderPathString, assertOnErrors );
    }

    return result;
}

SCompilationResult ShaderProgram::reCompileShaderImpl( EExecuteType inEt,
                                                       const String& inShaderPathString,
                                                       bool assertOnErrors )
{
    SCompilationResult result;

    const CUL::FS::Path inShaderPath( inShaderPathString );
    const auto extension = inShaderPath.getExtension();
    CShaderTypes::ShaderType type = CShaderTypes::getShaderType( extension );

    ShaderInfo& si = m_shaders[type];
    si.Path = inShaderPath;
    if( si.SU )
    {
        const std::uint32_t shaderId = si.SU->ID;
        // Detach before delete — GL object must still be valid for detach.
        detachShader( inEt, shaderId );
        getDevice()->deleteShaderUnit( si.SU );
        si.SU = nullptr;
    }

    result = compileShader( inEt, si.Path, assertOnErrors );

    return result;
}

SCompilationResult ShaderProgram::compileShader( EExecuteType inEt,
                                                 const String& shaderPath )
{
    return compileShader( inEt, shaderPath, true );
}

SCompilationResult ShaderProgram::compileShader( EExecuteType inEt,
                                                 const String& shaderPath,
                                                 bool assertOnErrors )
{
    SCompilationResult result;

    auto compileTask = [this, &result, &shaderPath, assertOnErrors, inEt]()
    {
        const CUL::FS::Path path{ shaderPath };
        const auto extension = path.getExtension();
        CShaderTypes::ShaderType type = CShaderTypes::getShaderType( extension );

        ShaderInfo si;
        si.Path = shaderPath;
        String erorrMessage;
        si.SU = getDevice()->createShaderUnit( path, assertOnErrors, erorrMessage );
        if( si.SU->State == EShaderUnitState::Loaded )
        {
            attachShader( inEt, si.SU->ID );
        }
        m_shaders[type] = si;
        result.State = si.SU->State;
    };

    switch( inEt )
    {
        case EExecuteType::Now:
        {
            compileTask();
            break;
        }
        case EExecuteType::WaitForCompletion:
        {
            RunOnRenderThread::getInstance().RunWaitForResult( compileTask );
            break;
        }
        default:
            CUL::Assert::check( false, "Unimplemented execution type." );
    }

    return result;
}

void ShaderProgram::attachShader( EExecuteType inEt, std::uint32_t id )
{
    switch( inEt )
    {
        case LOGLW::EExecuteType::None:
            CUL::Assert::check(
                false, "ShaderProgram::attachShader: wrong execution type: None." );
            break;
        case LOGLW::EExecuteType::WaitForCompletion:
            RunOnRenderThread::getInstance().RunWaitForResult(
                [this, id]()
                {
                    getDevice()->attachShader( m_shaderProgramId, id );
                } );
            break;
        case LOGLW::EExecuteType::ExecuteOnRenderThread:
            CUL::Assert::check(
                false,
                "ShaderProgram::attachShader: cannot link in OnRenderThread mode." );
            break;
        case LOGLW::EExecuteType::Now:
            getDevice()->attachShader( m_shaderProgramId, id );
            break;
        default:
            CUL::Assert::check( false,
                                "ShaderProgram::attachShader: wrong execution type." );
            break;
    }
}

void ShaderProgram::attachShaders( EExecuteType /*inEt*/ )
{
    for( const auto& su : m_shaders )
    {
        getDevice()->attachShader( m_shaderProgramId, su.second.SU->ID );
    }
}

void ShaderProgram::detachShader( EExecuteType /*inEt*/, std::uint32_t id )
{
    getDevice()->dettachShader( m_shaderProgramId, id );
}

void ShaderProgram::link( EExecuteType inEt )
{
    if( inEt == EExecuteType::Now )
    {
        linkImpl();
    }
    else if( inEt == EExecuteType::WaitForCompletion )
    {
        RunOnRenderThread::getInstance().RunWaitForResult(
            [this]()
            {
                linkImpl();
            } );
    }
    else
    {
        CUL::Assert::check( false, "ShaderProgram::link wrong execute type!" );
    }
}

void ShaderProgram::linkImpl()
{
    getDevice()->linkProgram( m_shaderProgramId );
    getDevice()->useProgram( m_shaderProgramId );
    m_linked = true;
    m_uniformMapping.clear();  // Might have changed on link.

    const auto attributes = getDevice()->fetchProgramAttributeInfo(
        static_cast<std::int32_t>( m_shaderProgramId ) );
    for( const auto& attribute : attributes )
    {
        ShaderVariable sv;
        sv.Name = attribute.Name;
        sv.Id = attribute.ID;
        sv.Size = attribute.Size;
        sv.TypeName = attribute.TypeName;
        sv.Type = attribute.Type;
        m_attributeMapping[attribute.Name] = sv;
    }

    const auto uniforms = getDevice()->fetchProgramUniformsInfo( m_shaderProgramId );
    for( const auto& uniform : uniforms )
    {
        ShaderVariable sv;
        sv.Name = uniform.Name;
        sv.Id = uniform.ID;
        sv.Size = uniform.Size;
        sv.TypeName = uniform.TypeName;
        sv.Type = uniform.Type;
        m_uniformMapping[uniform.Name] = sv;
    }
}

void ShaderProgram::validate()
{
    getDevice()->validateProgram( m_shaderProgramId );
}

unsigned int ShaderProgram::getId() const
{
    return m_shaderProgramId;
}

void ShaderProgram::create()
{
    RunOnRenderThread::getInstance().RunWaitForResult(
        [this]()
        {
            m_shaderProgramId = getDevice()->createProgram( getName() );
        } );
}

CShaderTypes::ShaderType ShaderProgram::getType() const
{
    return m_type;
}

void ShaderProgram::setUniform( EExecuteType inEt,
                                const String& inName,
                                UniformValue inValue )
{
    switch( inEt )
    {
        case EExecuteType::Now:
        {
            setUniformImpl( inName, inValue );
            break;
        }
        case EExecuteType::ExecuteOnRenderThread:
        {
            m_tasks.addTask(
                [this, inName, inValue]()
                {
                    setUniformImpl( inName, inValue );
                } );
            break;
        }
        default:
            CUL::Assert::check(
                false, "ShaderProgram::setUniform, not implemented execution type." );
    }
}

void ShaderProgram::setUniformImpl( const String& inName, UniformValue inValue )
{
    getDevice()->useProgram( m_shaderProgramId );

    const auto it = m_uniformMapping.find( inName );

    ShaderVariable* sv{ nullptr };
    if( it == m_uniformMapping.end() )
    {
        const std::int32_t location =
            getDevice()->getUniformLocation( m_shaderProgramId, inName );

        if( location == -1 )
        {
            return;
        }

        UniformInfo ui;
        if( getDevice()->fetchUniformInfo( ui, m_shaderProgramId, inName ) )
        {
            if( ui.Type == DataType::NONE )
            {
                auto x = 0;
            }

            ShaderVariable currentSV;
            currentSV.Id = ui.ID;
            currentSV.Name = inName;
            currentSV.Size = ui.Size;
            currentSV.Type = ui.Type;
            currentSV.TypeName = ui.TypeName;
            currentSV.Value = inValue;
            m_uniformMapping[inName] = currentSV;
            sv = &m_uniformMapping[inName];
        }
    }
    else
    {
        sv = &it->second;
    }

    switch( sv->Type )
    {
        case DataType::FLOAT:
        {
            getDevice()->setUniformValue( sv->Id, std::get<float>( inValue ) );
            break;
        }
        case DataType::FLOAT_MAT4:
        {
            getDevice()->setUniformValue( sv->Id, std::get<glm::mat4>( inValue ) );
            break;
        }
        case DataType::FLOAT_VEC3:
        {
            getDevice()->setUniformValue( sv->Id, std::get<glm::vec3>( inValue ) );
            break;
        }
        case DataType::FLOAT_VEC4:
        {
            getDevice()->setUniformValue( sv->Id, std::get<glm::vec4>( inValue ) );
            break;
        }
        case DataType::SAMPLER_1D:
        {
            getDevice()->setUniformValue( sv->Id, std::get<std::int32_t>( inValue ) );
            break;
        }
        case DataType::SAMPLER_2D:
        {
            getDevice()->setUniformValue( sv->Id, std::get<std::int32_t>( inValue ) );
            break;
        }
        default:
            throw std::logic_error( "Method not implemented" );
    }

    sv->Value = inValue;
    sv->Applied = true;
}

String ShaderProgram::getAttributeStr( const String& name )
{
    const std::int32_t uniformId = getUniformLocation( name );
    return String();
}

float ShaderProgram::getAttributeF( const String& name )
{
    const std::int32_t uniformId = getUniformLocation( name );
    return std::get<float>( m_uniformMapping[name].Value );
}

unsigned int ShaderProgram::getAttributeUi( const String& name )
{
    const std::int32_t uniformId = getUniformLocation( name );
    return std::get<std::uint32_t>( m_uniformMapping[name].Value );
}

int ShaderProgram::getAttributeI( const String& name )
{
    const std::int32_t uniformId = getUniformLocation( name );
    return std::get<std::int32_t>( m_uniformMapping[name].Value );
}

void ShaderProgram::enable()
{
    ProfilerScope( "ShaderProgram::enable" );

    CUL::Assert::check( m_shaderProgramId != 0u, "NO SHADER IS BEING USED." );
    if( m_linked ) [[likely]]
    {
        getDevice()->useProgram( m_shaderProgramId );
        m_tasks.executeAll();
    }
    else
    {
        m_tasks.executeAll();
    }

    CUL::Assert::check( m_linked, "NO SHADER IS BEING USED." );
}

void ShaderProgram::runOnRenderingThread( std::function<void( void )> inFunction )
{
    m_tasks.addTask( inFunction );
}

void ShaderProgram::disable()
{
    if( m_linked )
    {
        getDevice()->useProgram( 0 );
    }
}

EShaderUnitState ShaderProgram::getShaderUnitState(
    CShaderTypes::ShaderType inType ) const
{
    const auto it = m_shaders.find( inType );
    if( it == m_shaders.end() )
    {
        return EShaderUnitState::Unloaded;
    }

    return it->second.SU->State;
}

const ShaderProgram::ShaderVariable& ShaderProgram::getUniformValue( const String& name )
{
    const auto it = m_uniformMapping.find( name );
    ShaderVariable& result = it->second;

    if( result.Applied )
    {
        return result;
    }
    LOGLW::UniformValue uv =
        getDevice()->getUniformValue( m_shaderProgramId, result.Id, result.Type );
    result.Applied = true;
    result.Value = uv;

    return result;
}

std::vector<String> ShaderProgram::getUniformsNames()
{
    std::vector<String> result;

    for( const auto& uniform : m_uniformMapping )
    {
        result.push_back( uniform.first );
    }

    return result;
}

ShaderProgram::~ShaderProgram()
{
    release();
}

void ShaderProgram::release()
{
    if( m_shaderProgramId )
    {
        auto removeShaderTask = [this]()
        {
            getDevice()->removeProgram( m_shaderProgramId );
        };

        if( CUL::CULInterface::getInstance()
                ->getThreadUtils()
                .getIsCurrentThreadNameEqualTo( "RenderThread" ) )
        {
            removeShaderTask();
        }
        else
        {
            std::atomic_bool shaderRemoved = false;
            m_engine.addPreRenderTask(
                [removeShaderTask, &shaderRemoved]()
                {
                    removeShaderTask();
                    shaderRemoved = true;
                } );

            while( !shaderRemoved )
            {
            }
        }

        m_shaderProgramId = 0;
    }
    m_shaders.clear();
    m_uniformMapping.clear();
}

bool ShaderProgram::getIsLinked() const
{
    return m_linked;
}

std::int32_t ShaderProgram::getUniformLocation( const String& name ) const
{
    getDevice()->useProgram( m_shaderProgramId );

    const auto it = m_uniformMapping.find( name );
    if( it == m_uniformMapping.end() )

    {
        return -1;
    }

    return it->second.Id;
}

}  // namespace LOGLW