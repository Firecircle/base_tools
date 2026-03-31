cmake_minimum_required(VERSION 3.8)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 定义版本信息
set(PROJECT_VERSION_STR "1.0.0")
set(PROJECT_SOVERSION_STR "1")

project("infi-common" VERSION ${PROJECT_VERSION_STR})

# -----------------------------
# 设置输出目录
# -----------------------------
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# -----------------------------
# 收集源文件
# -----------------------------
set(COMMON_SOURCES)
set(COMMON_HEADERS)

foreach(subdir app basic queue thread timer)
    # 收集头文件 (.h 和 .hpp)
    file(GLOB_RECURSE headers_${subdir} 
        "${CMAKE_CURRENT_SOURCE_DIR}/${subdir}/*.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/${subdir}/*.hpp"
    )
    
    # 收集源文件 (.cpp 和可能的 .cc, .cxx 等)
    file(GLOB_RECURSE sources_${subdir} 
        "${CMAKE_CURRENT_SOURCE_DIR}/${subdir}/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/${subdir}/*.cxx"
        "${CMAKE_CURRENT_SOURCE_DIR}/${subdir}/*.cc"
    )
    
    list(APPEND COMMON_HEADERS ${headers_${subdir}})
    list(APPEND COMMON_SOURCES ${sources_${subdir}})
endforeach()

# -----------------------------
# 🔗 创建构建时符号链接：build/infi-common -> ../
# -----------------------------
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/infi-common
    COMMAND ${CMAKE_COMMAND} -E remove_directory infi-common
    COMMAND ${CMAKE_COMMAND} -E create_symlink ${CMAKE_CURRENT_SOURCE_DIR} infi-common
    COMMENT "Creating symlink: build/infi-common -> source root"
    VERBATIM
)

add_custom_target(CreateSymlinks ALL
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/infi-common
)

# -----------------------------
# 创建库
# -----------------------------
add_library(infi-common SHARED ${COMMON_SOURCES})

# 依赖符号链接，确保它先创建
add_dependencies(infi-common CreateSymlinks)

# 导出宏
target_compile_definitions(infi-common PRIVATE LIB_DYNAMIC)

# -----------------------------
# 包含目录：构建时和安装后
# -----------------------------
target_include_directories(infi-common PUBLIC
    # 构建时：build/infi-common/... 可访问
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
    # 安装后：头文件在 include/infi-common/...
    $<INSTALL_INTERFACE:include>
)

# -----------------------------
# 输出属性
# -----------------------------
set_target_properties(infi-common PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_SOVERSION_STR}
    OUTPUT_NAME "infi-common"
    PUBLIC_HEADER "${COMMON_HEADERS}"
)


# -----------------------------
# 安装
# -----------------------------
install(TARGETS infi-common
    EXPORT infi-common-targets
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
    PUBLIC_HEADER DESTINATION include/infi-common
)

if(UNIX AND NOT APPLE)
    install(FILES ${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/libinfi-common.so
        DESTINATION lib
        COMPONENT Runtime)
endif()

# 按子目录安装头文件（包含 .h 和 .hpp）
foreach(subdir app basic queue thread timer)
    if(headers_${subdir})
        # 收集该子目录下的 .h 和 .hpp 文件
        file(GLOB_RECURSE header_files_${subdir}
            "${CMAKE_CURRENT_SOURCE_DIR}/${subdir}/*.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/${subdir}/*.hpp"
        )
        
        if(header_files_${subdir})
            install(FILES ${header_files_${subdir}} DESTINATION include/infi-common/${subdir})
        endif()
    endif()
endforeach()

# -----------------------------
# 导出配置
# -----------------------------
install(EXPORT infi-common-targets
    FILE infi-common-targets.cmake
    NAMESPACE infi::
    DESTINATION share/infi-common
)

include(CMakePackageConfigHelpers)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/infi-common-config.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/infi-common-config.cmake"
    INSTALL_DESTINATION share/infi-common
)

install(FILES "${CMAKE_CURRENT_BINARY_DIR}/infi-common-config.cmake"
    DESTINATION share/infi-common)

# -----------------------------
# 测试可执行文件
# -----------------------------
file(GLOB TEST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/test/*.cpp")
foreach(test_src ${TEST_SOURCES})
    get_filename_component(test_name ${test_src} NAME_WE)
    add_executable(${test_name} ${test_src})
    target_include_directories(${test_name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(${test_name} PRIVATE infi-common)
endforeach()