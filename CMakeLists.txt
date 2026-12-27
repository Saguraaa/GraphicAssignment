cmake_minimum_required(VERSION 3.20)
project(Campus LANGUAGES C CXX)

# Keep the executable and its copies of shaders/assets outside the source tree.
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_CURRENT_BINARY_DIR)
    message(FATAL_ERROR "Choose a separate build directory with cmake -S . -B build")
endif()

# A ZIP or a checkout without Git LFS may contain pointers instead of assets.
file(GLOB_RECURSE scene_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/*")
foreach(path IN LISTS scene_files)
    file(SIZE "${path}" bytes)
    if(bytes LESS 1024)
        file(READ "${path}" header LIMIT 48)
        if(header MATCHES "^version https://git-lfs.github.com/spec/")
            message(FATAL_ERROR "Missing Git LFS data for ${path}. Run git lfs install and git lfs pull in the clone, then reconfigure.")
        endif()
    endif()
endforeach()

set(toolkit "${CMAKE_CURRENT_SOURCE_DIR}/third_party/OpenGLTK")
add_executable(Campus
    src/main.cpp
    src/app/CampusControls.cpp
    src/app/CampusSettings.cpp
    src/app/SettingsMenu.cpp
    src/assets/GaussianCloud.cpp
    src/assets/GltfLoader.cpp
    src/assets/GpuAssets.cpp
    src/assets/ResourceManager.cpp
    src/assets/Texture.cpp
    src/assets/TriMesh.cpp
    src/scene/Camera.cpp
    src/scene/CampusAssets.cpp
    src/scene/Player.cpp
    src/scene/Scene.cpp
    src/scene/Walkthrough.cpp
    src/render/GaussianOrder.cpp
    src/render/GaussianPainter.cpp
    src/render/GlobalIllumination.cpp
    src/render/InitShader.cpp
    src/render/MeshPainter.cpp
    src/render/RayScene.cpp
    src/render/Renderer.cpp
    src/render/ShadowMap.cpp
    "${toolkit}/glad.c"
)
target_compile_features(Campus PRIVATE cxx_std_17)
target_include_directories(Campus PRIVATE src third_party "${toolkit}/include")

if(WIN32)
    # The included GLFW binaries target Windows x64.
    configure_file("${toolkit}/lib/glfw3dll.lib" glfw3dll.lib COPYONLY)
    target_link_libraries(Campus PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/glfw3dll.lib")
    if(MSVC)
        target_compile_options(Campus PRIVATE /utf-8)
        target_compile_definitions(Campus PRIVATE NOMINMAX)
    elseif(MINGW)
        target_link_options(Campus PRIVATE -municode -static-libgcc -static-libstdc++)
    endif()
else()
    find_package(glfw3 3.3 REQUIRED)
    target_link_libraries(Campus PRIVATE glfw ${CMAKE_DL_LIBS})
endif()

# Refresh runtime files even when the executable itself did not change.
set(runtime "$<TARGET_FILE_DIR:Campus>")
set(copy_tree copy_directory)
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.26)
    set(copy_tree copy_directory_if_different)
endif()
add_custom_target(resources
    COMMAND "${CMAKE_COMMAND}" -E ${copy_tree} "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "${runtime}/shaders"
    COMMAND "${CMAKE_COMMAND}" -E ${copy_tree} "${CMAKE_CURRENT_SOURCE_DIR}/assets" "${runtime}/assets"
    VERBATIM
)
if(WIN32)
    add_custom_command(TARGET resources POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${toolkit}/lib/glfw3.dll" "${runtime}"
        VERBATIM
    )
    install(FILES "${toolkit}/lib/glfw3.dll" DESTINATION .)
endif()
add_dependencies(Campus resources)

install(TARGETS Campus RUNTIME DESTINATION .)
install(DIRECTORY assets shaders DESTINATION .)
install(FILES ASSETS.md DESTINATION .)
install(FILES third_party/NOTICE.txt DESTINATION third_party)
