cmake_minimum_required(VERSION 3.25)
project(socom_me LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(SOCOM_SANITIZE "Build with address and undefined-behaviour sanitizers" OFF)

add_library(socom_options INTERFACE)
target_compile_options(socom_options INTERFACE
	-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Werror)
if(SOCOM_SANITIZE)
	target_compile_options(socom_options INTERFACE -fsanitize=address,undefined -fno-sanitize-recover=all)
	target_link_options(socom_options INTERFACE -fsanitize=address,undefined)
endif()

add_library(socom_cache STATIC src/cache/cache_key.cpp src/cache/sha256.cpp src/cache/store.cpp)
target_include_directories(socom_cache PUBLIC src)
target_link_libraries(socom_cache PUBLIC socom_options)

find_package(ZLIB REQUIRED)
add_library(socom_disc STATIC src/disc/cso.cpp src/disc/disc.cpp src/disc/file.cpp)
target_include_directories(socom_disc PUBLIC src)
target_link_libraries(socom_disc PUBLIC socom_options PRIVATE ZLIB::ZLIB)

add_library(socom_vfs STATIC src/vfs/iso9660.cpp)
target_link_libraries(socom_vfs PUBLIC socom_disc)

add_executable(disc_files src/apps/disc_files.cpp)
target_link_libraries(disc_files PRIVATE socom_vfs ZLIB::ZLIB)
add_library(socom_formats STATIC src/formats/actions.cpp src/formats/animation.cpp src/formats/animset.cpp src/formats/collision.cpp src/formats/level.cpp src/formats/mesh.cpp src/formats/names.cpp src/formats/parts.cpp src/formats/pixels.cpp src/formats/skeleton.cpp
	src/formats/texture.cpp src/formats/universe.cpp src/formats/zar.cpp src/formats/zdb.cpp)
target_link_libraries(socom_formats PUBLIC socom_vfs PRIVATE ZLIB::ZLIB)

add_executable(disc_containers src/apps/disc_containers.cpp)
target_link_libraries(disc_containers PRIVATE socom_formats ZLIB::ZLIB)
add_executable(disc_meshes src/apps/disc_meshes.cpp)
target_link_libraries(disc_meshes PRIVATE socom_formats ZLIB::ZLIB)
add_executable(disc_textures src/apps/disc_textures.cpp)
target_link_libraries(disc_textures PRIVATE socom_formats ZLIB::ZLIB)
add_executable(texture_decode src/apps/texture_decode.cpp)
target_link_libraries(texture_decode PRIVATE socom_formats)
add_executable(vertex_decode src/apps/vertex_decode.cpp)
target_link_libraries(vertex_decode PRIVATE socom_formats)
add_executable(disc_compare src/apps/disc_compare.cpp)
target_link_libraries(disc_compare PRIVATE socom_disc)

enable_testing()
add_executable(cache_key_test tests/cache_key_test.cpp)
target_link_libraries(cache_key_test PRIVATE socom_cache)
add_test(NAME cache_key COMMAND cache_key_test)

add_executable(disc_test tests/disc_test.cpp)
target_link_libraries(disc_test PRIVATE socom_disc ZLIB::ZLIB)
add_test(NAME disc COMMAND disc_test)

add_executable(iso9660_test tests/iso9660_test.cpp)
target_link_libraries(iso9660_test PRIVATE socom_vfs)
add_test(NAME iso9660 COMMAND iso9660_test)

add_executable(containers_test tests/containers_test.cpp)
target_link_libraries(containers_test PRIVATE socom_formats ZLIB::ZLIB)
add_test(NAME containers COMMAND containers_test)

add_executable(mesh_test tests/mesh_test.cpp)
target_link_libraries(mesh_test PRIVATE socom_formats)
add_test(NAME mesh COMMAND mesh_test)

add_executable(animation_test tests/animation_test.cpp)
target_link_libraries(animation_test PRIVATE socom_convert)
add_test(NAME animation COMMAND animation_test)

add_executable(level_test tests/level_test.cpp)
target_link_libraries(level_test PRIVATE socom_formats)
add_test(NAME level COMMAND level_test)

add_executable(collision_test tests/collision_test.cpp)
target_link_libraries(collision_test PRIVATE socom_formats)
add_test(NAME collision COMMAND collision_test)

add_executable(texture_test tests/texture_test.cpp)
target_link_libraries(texture_test PRIVATE socom_formats)
add_test(NAME texture COMMAND texture_test)

add_library(socom_convert STATIC src/convert/lighting.cpp src/convert/model.cpp src/convert/motion.cpp src/convert/pose.cpp src/convert/texture.cpp)
target_link_libraries(socom_convert PUBLIC socom_cache socom_formats)
add_executable(disc_animsets src/apps/disc_animsets.cpp)
target_link_libraries(disc_animsets PRIVATE socom_formats)
add_executable(disc_collision src/apps/disc_collision.cpp)
target_link_libraries(disc_collision PRIVATE socom_formats)
add_executable(disc_animations src/apps/disc_animations.cpp)
target_link_libraries(disc_animations PRIVATE socom_convert)
add_executable(light_vertices src/apps/light_vertices.cpp)
target_link_libraries(light_vertices PRIVATE socom_convert)
add_library(socom_assets STATIC src/assets/library.cpp)
target_link_libraries(socom_assets PUBLIC socom_convert)
add_executable(disc_models src/apps/disc_models.cpp)
target_link_libraries(disc_models PRIVATE socom_assets)
add_executable(model_test tests/model_test.cpp)
target_link_libraries(model_test PRIVATE socom_assets ZLIB::ZLIB)
add_test(NAME model COMMAND model_test)
add_executable(disc_convert src/apps/disc_convert.cpp)
target_link_libraries(disc_convert PRIVATE socom_convert)
add_executable(store_test tests/store_test.cpp)
target_link_libraries(store_test PRIVATE socom_convert)
add_test(NAME store COMMAND store_test)

add_executable(pixels_test tests/pixels_test.cpp)
target_link_libraries(pixels_test PRIVATE socom_formats)
add_test(NAME pixels COMMAND pixels_test)

add_library(socom_sim STATIC src/sim/ground.cpp src/sim/save.cpp src/sim/simulation.cpp)
target_link_libraries(socom_sim PUBLIC socom_formats PRIVATE ZLIB::ZLIB)
add_executable(sim_test tests/sim_test.cpp)
target_link_libraries(sim_test PRIVATE socom_sim ZLIB::ZLIB)
add_test(NAME sim COMMAND sim_test)

find_package(Vulkan REQUIRED COMPONENTS glslc)
find_package(SDL3 REQUIRED)
set(shader_dir ${CMAKE_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${shader_dir})
set(shader_outputs)
foreach(shader color.vert color.frag)
	set(source ${CMAKE_SOURCE_DIR}/src/render/shaders/${shader})
	add_custom_command(OUTPUT ${shader_dir}/${shader}.inc
		COMMAND Vulkan::glslc --target-env=vulkan1.3 -O -mfmt=c ${source} -o ${shader_dir}/${shader}.inc
		DEPENDS ${source} VERBATIM)
	list(APPEND shader_outputs ${shader_dir}/${shader}.inc)
endforeach()

add_library(socom_render STATIC src/render/renderer.cpp src/render/vulkan.cpp ${shader_outputs})
target_include_directories(socom_render PUBLIC src PRIVATE ${shader_dir})
target_link_libraries(socom_render PUBLIC socom_options Vulkan::Vulkan)

add_library(socom_platform STATIC src/platform/controls.cpp src/platform/letterbox.cpp src/platform/window.cpp)
target_link_libraries(socom_platform PUBLIC socom_render socom_sim SDL3::SDL3)

add_executable(socom_view src/apps/socom_view.cpp)
target_link_libraries(socom_view PRIVATE socom_platform)

add_executable(socom_assets_view src/apps/socom_assets_view.cpp)
target_link_libraries(socom_assets_view PRIVATE socom_assets socom_platform)

add_library(socom_play_parts STATIC src/apps/character.cpp src/apps/chase.cpp src/apps/overlay.cpp)
target_link_libraries(socom_play_parts PUBLIC socom_assets socom_sim socom_render)
add_executable(play_test tests/play_test.cpp)
target_link_libraries(play_test PRIVATE socom_play_parts)
add_test(NAME play COMMAND play_test)
add_executable(socom_play src/apps/socom_play.cpp)
target_link_libraries(socom_play PRIVATE socom_play_parts socom_platform)
add_executable(sim_run src/apps/sim_run.cpp)
target_link_libraries(sim_run PRIVATE socom_assets socom_sim)

add_executable(socom_shots src/apps/socom_shots.cpp)
target_link_libraries(socom_shots PRIVATE socom_render)

add_executable(render_test tests/render_test.cpp)
target_link_libraries(render_test PRIVATE socom_platform)
add_test(NAME render COMMAND render_test)
# A driver that is unloaded before the leak check makes its own lasting allocations look lost.
set_tests_properties(render PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1")
