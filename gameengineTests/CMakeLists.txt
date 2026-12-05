cmake_minimum_required(VERSION 3.5.0 FATAL_ERROR)

cmake_policy(SET CMP0069 NEW)

get_filename_component( basename ${CMAKE_CURRENT_SOURCE_DIR} NAME )

project( ${basename} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)

set(EXEC_DYNAMIC ${PROJECT_NAME}_dynamic)
set(EXEC_STATIC ${PROJECT_NAME}_static)

message( "[gameengine test] Compiler: ${CMAKE_CXX_COMPILER_ID}" )
message( "[gameengine test] Simulate: ${CMAKE_CXX_SIMULATE_ID}" )

if (MSVC)
    add_compile_options( /MP )
else()
    if(CMAKE_CXX_SIMULATE_ID MATCHES "MSVC")
    else()
        add_compile_options(-Wall -Wextra -pedantic)
    endif()
endif()

include_directories(src)
file( GLOB_RECURSE SOURCES inc/*.hpp src/*.hpp src/*.cpp )
source_group( TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCES} )

add_executable(${EXEC_DYNAMIC} ${SOURCES})
add_executable(${EXEC_STATIC} ${SOURCES})

cul_setup_target(${EXEC_DYNAMIC})
cul_setup_target(${EXEC_STATIC})

if (MSVC)
    set_target_properties(
        ${EXEC_DYNAMIC}
        PROPERTIES
            OUTPUT_NAME ${EXEC_DYNAMIC}
            SUFFIX ".exe"
    )
    set_target_properties(
        ${EXEC_STATIC}
        PROPERTIES
            OUTPUT_NAME ${EXEC_STATIC}
            SUFFIX ".exe"
    )
else()
    set_target_properties(
        ${EXEC_DYNAMIC}
        PROPERTIES
            OUTPUT_NAME ${EXEC_DYNAMIC}
            SUFFIX ".bin"
    )
    set_target_properties(
        ${EXEC_STATIC}
        PROPERTIES
            OUTPUT_NAME ${EXEC_STATIC}
            SUFFIX ".bin"
    )
endif()

target_link_libraries(${EXEC_DYNAMIC} gameengine_dynamic gtest gmock )
target_link_libraries(${EXEC_STATIC} gameengine_static gtest gmock )

target_include_directories(${EXEC_DYNAMIC} PRIVATE inc)
target_include_directories(${EXEC_DYNAMIC} PRIVATE src)

target_include_directories(${EXEC_STATIC} PRIVATE inc)
target_include_directories(${EXEC_STATIC} PRIVATE src)

set_property( TARGET ${EXEC_DYNAMIC} PROPERTY INTERPROCEDURAL_OPTIMIZATION_DEBUG false )
set_property( TARGET ${EXEC_DYNAMIC} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELWITHDEBINFO true )
set_property( TARGET ${EXEC_DYNAMIC} PROPERTY INTERPROCEDURAL_OPTIMIZATION_MINSIZEREL true )
set_property( TARGET ${EXEC_DYNAMIC} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE true )
set_property( TARGET ${EXEC_STATIC} PROPERTY INTERPROCEDURAL_OPTIMIZATION_DEBUG false )
set_property( TARGET ${EXEC_STATIC} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELWITHDEBINFO true )
set_property( TARGET ${EXEC_STATIC} PROPERTY INTERPROCEDURAL_OPTIMIZATION_MINSIZEREL true )
set_property( TARGET ${EXEC_STATIC} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE true )

set_property(TARGET ${EXEC_DYNAMIC} PROPERTY FOLDER "Tests")
set_property(TARGET ${EXEC_STATIC} PROPERTY FOLDER "Tests")

if (MSVC)
    set_target_properties( ${EXEC_DYNAMIC} PROPERTIES LINK_FLAGS "/INCREMENTAL:NO" )
    set_target_properties( ${EXEC_STATIC} PROPERTIES LINK_FLAGS "/INCREMENTAL:NO" )

    message( "[gameengine test] Setting gameengine tests run dir to: ${OGLW_TESTS_RUN_DIR}" )
    set_target_properties( ${EXEC_DYNAMIC} PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${OGLW_TESTS_RUN_DIR}" )
    set_target_properties( ${EXEC_STATIC} PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${OGLW_TESTS_RUN_DIR}" )
    set_target_properties( ${EXEC_DYNAMIC} PROPERTIES VS_DEBUGGER_COMMAND_ARGUMENTS  "--gtest_break_on_failure" )
    set_target_properties( ${EXEC_STATIC} PROPERTIES VS_DEBUGGER_COMMAND_ARGUMENTS  "--gtest_break_on_failure" )
endif()

add_test(
    NAME ${EXEC_DYNAMIC}
    COMMAND ${EXEC_DYNAMIC}
    WORKING_DIRECTORY ${OGLW_TESTS_RUN_DIR}
)
add_test(
    NAME ${EXEC_STATIC}
    COMMAND ${EXEC_STATIC}
    WORKING_DIRECTORY ${OGLW_TESTS_RUN_DIR}
)
