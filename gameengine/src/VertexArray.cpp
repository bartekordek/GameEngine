#include "gameengine/VertexArray.hpp"
#include "gameengine/IGameEngine.hpp"
#include "gameengine/IRenderDevice.hpp"
#include "gameengine/IndexBuffer.hpp"
#include "gameengine/Shaders/ShaderProgram.hpp"
#include "RunOnRenderThread.hpp"
#include "CUL/Profiling/Profiler.hpp"
#include "CUL/Filesystem/FileFactory.hpp"
#include "CUL/Threading/ThreadUtil.hpp"
#include "CUL/STL_IMPORTS/STD_vector.hpp"

using namespace LOGLW;

std::vector<VertexArray*> g_vertexList;
std::mutex g_vertexListMtx;

void addVertex( VertexArray* inVertex )
{
    std::lock_guard<std::mutex> locker( g_vertexListMtx );
    g_vertexList.push_back( inVertex );
}

void removeVertex( VertexArray* inVertex )
{
    std::lock_guard<std::mutex> locker( g_vertexListMtx );
    const auto it = std::find_if( g_vertexList.begin(),
                                  g_vertexList.end(),
                                  [inVertex]( VertexArray* current )
                                  {
                                      return inVertex == current;
                                  } );

    if( it != g_vertexList.end() )
    {
        g_vertexList.erase( it );
    }
}

VertexArray::VertexArray() : IRenderable( false )
{
    m_vertexData = std::make_unique<VertexData>();

    RunOnRenderThread::getInstance().Run(
        [this]()
        {
            createVAO();
        } );
    addVertex( this );
}

void VertexArray::onNameChange( const CUL::StringWr& inName )
{
    CUL::IName::onNameChange( inName );

    RunOnRenderThread::getInstance().RunWaitForResult(
        [this, &inName]()
        {
            getDevice()->setObjectName( EObjectType::VERTEX_ARRAY, m_vaoId, inName );
            std::uint8_t index = 0u;
            for( auto& vbo : m_vbos )
            {
                const char* nameStr = *getName();

                constexpr std::size_t bufferSize{ 1024u };
                char buffer[bufferSize];
                snprintf( buffer, bufferSize, "%s/vbo%d", nameStr, index );

                vbo->setName( buffer );
                ++index;
            }
        } );
}

void VertexArray::updateData( const DataWrapper& inData )
{
    auto it = std::find_if( m_vbos.begin(),
                            m_vbos.end(),
                            [&inData]( const std::unique_ptr<VertexBuffer>& current )
                            {
                                return current->getAttributeName().equals( inData.Name );
                            } );
    if( it == m_vbos.end() )
    {
        addData( inData );
        return;
    }

    it->get()->updateVertexData( inData );
}

void VertexArray::addData( const DataWrapper& inData )
{
    bind();
    DataWrapper inDataCopy = inData;
    inDataCopy.VAO = m_vaoId;
    inDataCopy.Index = m_vbos.size();
    auto vbo = new VertexBuffer( inDataCopy );
    m_vbos.emplace_back( vbo );
}

void VertexArray::addIndexData( const std::vector<std::uint32_t>& inData )
{
    bind();
    if( m_indexBuffer == nullptr )
    {
        m_indexBuffer = std::make_unique<IndexBuffer>();
    }
    m_indexBuffer->loadData( inData );
}

BuffIDType VertexArray::getId() const
{
    return m_vaoId;
}

VertexBuffer* VertexArray::addVertexBuffer( const VertexData& data )
{
    return createVBOs( data );
}

void VertexArray::ensureIndexBuffer( const CUL::DataWrapper& indices )
{
    if( indices.getIsEmpty() )
    {
        return;
    }

    RunOnRenderThread::getInstance().RunWaitForResult(
        [this, &indices]()
        {
            bind();
            if( m_indexBuffer == nullptr )
            {
                m_indexBuffer = std::make_unique<IndexBuffer>();
            }
            m_indexBuffer->loadData( indices );
        } );
}

void VertexArray::updateVertexBuffer( const VertexData& data )
{
    m_vertexData->Attributes = data.Attributes;
    m_vertexData->Data = data.Data;
    m_vertexData->Indices = data.Indices;
    m_vertexData->primitiveType = data.primitiveType;
    m_vertexData->VAO = m_vaoId;

    ensureIndexBuffer( data.Indices );

    if( m_vbos.empty() )
    {
        createVBOs( *m_vertexData );
    }
    else
    {
        m_vbos[0]->setVertexData( *m_vertexData );
    }
}

void VertexArray::render()
{
    ProfilerScope( "VertexArray::render" );

    const size_t vbosCount = (size_t)m_vbos.size();

    bind();

    if( IndexBuffer* ib = m_indexBuffer.get() )
    {
        ib->bind();
        getDevice()->drawElements( m_vertexData->primitiveType,
                                   m_indexBuffer->getData() );
    }
    else
    {
        getDevice()->drawArrays(
            m_vaoId,
            m_vertexData->primitiveType,
            0,
            static_cast<std::uint32_t>( m_vertexData->Data.getSize() ) );
    }

    if( m_unbindBuffersAfterDraw )
    {
        unbind();
    }
}

VertexBuffer* VertexArray::getVertexBuffer( std::size_t inIndex )
{
    return m_vbos[inIndex].get();
}

void VertexArray::updateVertexData( std::size_t inIndex )
{
    m_vbos[inIndex]->updateVertexData( false );
}

VertexBuffer* VertexArray::createVBOs( const VertexData& data )
{
    ensureIndexBuffer( data.Indices );

    auto vbo = new VertexBuffer( data );
    m_vbos.emplace_back( vbo );
    return vbo;
}

void VertexArray::createVAO()
{
    CUL::Assert::check( m_vaoId == 0u, "VAO ALREADY CREATED!" );
    m_vaoId = IUtilityUser::getDevice()->generateBuffer( BufferTypes::VERTEX_ARRAY );
}

void VertexArray::bind()
{
    getDevice()->bindBuffer( LOGLW::BufferTypes::VERTEX_ARRAY, m_vaoId );
    m_bufferTasks.executeAll();
}

void VertexArray::unbind()
{
    getDevice()->bindBuffer( LOGLW::BufferTypes::VERTEX_ARRAY, 0 );
}

void VertexArray::setName( const char* name, ... )
{
    constexpr std::size_t bufferSize{ 1024u };
    char buffer[bufferSize];
    va_list args;
    va_start( args, name );
    int written = vsnprintf( buffer, bufferSize, name, args );

    if( written < 0 || written >= static_cast<int>( bufferSize ) )
    {
        // truncated or error
        // VERY useful debug signal
        auto x = 0;
    }
    va_end( args );
    setName( CUL::StringWr( buffer ) );
}

void VertexArray::setName( const CUL::StringWr& inName )
{
    CUL::IName::setName( inName );
    std::uint16_t id{ 0u };
    for( std::unique_ptr<VertexBuffer>& vbo : m_vbos )
    {
        vbo->setName( "%s/vbo%d", *getName(), id++ );
    }

    if( m_indexBuffer )
    {
        m_indexBuffer->setName( "%s/index_buffer", *getName() );
    }
}

VertexArray::~VertexArray()
{
    if( CUL::CULInterface::getInstance()->getThreadUtils().getIsCurrentThreadNameEqualTo(
            "RenderThread" ) )
    {
        release();
    }
    else
    {
        getEngine().addPreRenderTask(
            [this]()
            {
                release();
            } );
    }

    removeVertex( this );
}

void VertexArray::release()
{
    getDevice()->deleteBuffer( LOGLW::BufferTypes::VERTEX_ARRAY, m_vaoId );
}
