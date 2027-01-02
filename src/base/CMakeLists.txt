add_library(taco_base STATIC)

target_sources(taco_base
    PRIVATE
        file_io.cpp
        file_list.cpp
        hasher.cpp
        image_decompressor.cpp
        logger.cpp
        socket.cpp
        spec_math.cpp
        string_format.cpp
        timer.cpp
)

target_sources(taco_base
    PUBLIC
        FILE_SET HEADERS
        BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/../.."
        FILES
            assert.h
            color.h
            enum_helpers.h
            file_list.h
            hasher.h
            image_decompressor.h
            lock_free_queue.h
            ring_buffer.h
            socket.h
            string_format.h
            timer.h
)

target_sources(taco_base
    PUBLIC
        FILE_SET modules TYPE CXX_MODULES
        FILES
            constants.ixx
            file_io.ixx
            logger.ixx
            math.ixx
            matrix.ixx
            rectangle.ixx
            spec_math.ixx
            string_hash.ixx
            vector.ixx
            time.ixx
)

target_include_directories(taco_base PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/../..")
target_link_libraries(taco_base
    PUBLIC glm::glm-header-only
    PRIVATE plog::plog
)
use_props(taco_base "${CMAKE_CONFIGURATION_TYPES}" "${DEFAULT_CXX_PROPS}")
target_compile_definitions(taco_base
    PUBLIC ${Common_Definitions} GLM_FORCE_DEPTH_ZERO_TO_ONE
    PRIVATE PLOG_CHAR_IS_UTF8=1
)

add_executable(Base_Tests
    file_io_test.cpp
    lock_free_queue_test.cpp
    logger_test.cpp
    math_test.cpp
    ring_buffer_test.cpp
    string_format_test.cpp
)

target_link_libraries(Base_Tests
    PRIVATE
        gtest_main
        taco_base
)
use_props(Base_Tests "${CMAKE_CONFIGURATION_TYPES}" "${DEFAULT_CXX_PROPS}")

include(GoogleTest)
gtest_discover_tests(Base_Tests)
