# PS5 Vulkan Template - the title's build (ps5/tools/build.sh drives it).
#
# Configured with the payload SDK's toolchain (toolchain/prospero.cmake), as
# PS5_Vulkan builds the CTS for the console. It compiles the base class, the
# samples listed in src/samples.cpp (each in a namespace of its own), the
# launcher and the third-party code into objects, then tools/link-title.sh
# links them with RADV and packages the title folder.
#
# Copyright (C) 2026 Mihawk
# SPDX-License-Identifier: MIT

cmake_minimum_required(VERSION 3.20)
project(ps5_vulkan_samples C CXX)

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
# The title's name, from its identity: klog's prefix and the menu's heading
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/param.json param_json)
string(JSON PS5_TITLE_NAME GET "${param_json}" localizedParameters en-US titleName)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS sce_sys/param.json)
set(PS5_VULKAN_DIR "${ROOT}/../PS5_Vulkan" CACHE PATH "the PS5_Vulkan checkout (RADV archive, link recipe, packaging)")
# PS5_PAYLOAD_SDK: the SDK the toolchain file came from (tools/setup-sdk.sh's pin)
# The host reference build: the same code on the PC's Vulkan driver, with a
# headless surface, reading and writing in PS5_HOST_APP_ROOT (tools/host-reference.sh)
# FFmpeg's and json-c's headers: the console archive's own, or those of the libraries another platform links
set(JF_DEPS_INCLUDE src/jf/include CACHE PATH "FFmpeg and json-c headers")
option(PS5_HOST_REFERENCE "build for the PC, as a reference for the console's pictures" OFF)
set(PS5_HOST_APP_ROOT "${CMAKE_BINARY_DIR}/app" CACHE PATH "the host reference build's title folder")

# The samples: one SAMPLE(id, ...) line each in src/samples.cpp
file(READ src/samples.cpp samples_cpp)
string(REGEX MATCHALL "\n[ \t]*SAMPLE\\([a-z0-9_]+," sample_entries "${samples_cpp}")
set(PS5_SAMPLES)
foreach(entry IN LISTS sample_entries)
	string(REGEX REPLACE ".*SAMPLE\\(([a-z0-9_]+),$" "\\1" id "${entry}")
	list(APPEND PS5_SAMPLES ${id})
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/samples.cpp)
message(STATUS "PS5 samples: ${PS5_SAMPLES}")

set(sample_sources)
foreach(id IN LISTS PS5_SAMPLES)
	set(ID ${id})
	set(SOURCE ${ROOT}/examples/${id}/${id}.cpp)
	if(EXISTS ${ROOT}/examples/${id}/main.cpp)
		set(SOURCE ${ROOT}/examples/${id}/main.cpp)
	endif()
	configure_file(src/wrap.cpp.in ${CMAKE_BINARY_DIR}/wrap/${id}.cpp @ONLY)
	list(APPEND sample_sources ${CMAKE_BINARY_DIR}/wrap/${id}.cpp)
endforeach()
file(WRITE ${CMAKE_BINARY_DIR}/samples.txt "${PS5_SAMPLES}")

file(GLOB base_sources ${ROOT}/base/*.cpp)
list(FILTER base_sources EXCLUDE REGEX "VulkanAndroid|VulkanOHOS")
set(third_party_sources
	${ROOT}/external/imgui/imgui.cpp
	${ROOT}/external/imgui/imgui_demo.cpp
	${ROOT}/external/imgui/imgui_draw.cpp
	${ROOT}/external/imgui/imgui_widgets.cpp
	# libktx reads the samples' .ktx files; its Vulkan calls (vkloader.c) go
	# through volk like the rest
	${ROOT}/external/ktx/lib/texture.c
	${ROOT}/external/ktx/lib/hashlist.c
	${ROOT}/external/ktx/lib/checkheader.c
	${ROOT}/external/ktx/lib/swap.c
	${ROOT}/external/ktx/lib/memstream.c
	${ROOT}/external/ktx/lib/filestream.c
	${ROOT}/external/ktx/lib/vkloader.c
	third_party/volk/volk.c)
set_source_files_properties(${third_party_sources} PROPERTIES COMPILE_OPTIONS "-w")

# The Android TV app (android/build.sh): the reference build's code with android/platform_android.cpp for the system
option(JF_ANDROID "build the Android TV app's library" OFF)
if(JF_ANDROID)
	set(PS5_HOST_REFERENCE ON)
	set(NDK_GLUE ${ANDROID_NDK}/sources/android/native_app_glue)
	set(platform_source ${ROOT}/android/platform_android.cpp ${ROOT}/android/video_codec.cpp ${ROOT}/android/sound_pass.cpp ${ROOT}/android/path_wrap.c ${NDK_GLUE}/android_native_app_glue.c)
	set(app_root /app0)
	set(surface_platform VK_USE_PLATFORM_HEADLESS_EXT PS5_HOST_REFERENCE JF_ANDROID "PS5_APP_ROOT=\"/app0\"")
	set_source_files_properties(src/main.cpp PROPERTIES COMPILE_DEFINITIONS "main=mortalfin_main")
elseif(PS5_HOST_REFERENCE)
	set(platform_source src/platform_host.c src/port/pass_host.cpp)
	set(app_root ${PS5_HOST_APP_ROOT})
	set(surface_platform VK_USE_PLATFORM_HEADLESS_EXT PS5_HOST_REFERENCE "PS5_APP_ROOT=\"${PS5_HOST_APP_ROOT}\"")
else()
	set(platform_source src/platform.c)
	set(app_root /app0)
	set(surface_platform _DIRECT2DISPLAY)
endif()
add_library(samples OBJECT
	${base_sources}
	${third_party_sources}
	${sample_sources}
	src/main.cpp
	src/launcher.cpp
	src/samples.cpp
	src/example_ps5.cpp
	src/jf/http_client.c
	src/jf/jellyfin.c
	src/jf/capabilities.c
	src/jf/jf_identity.c
	src/jf/jf_gate.cpp
	src/jf/jf_tls.cpp
	src/jf/jf_probe.cpp
	src/jf/jf_avio.cpp
	src/jf/jf_player.cpp
	src/jf/jf_playback_features.cpp
	src/jf/jf_hdrpass.cpp
	src/jf/jf_backdrop.cpp
	${platform_source})
if(NOT PS5_HOST_REFERENCE)
	# What only the console needs or has: libc stand-ins, its video decoder, its HDR switch
	target_sources(samples PRIVATE
		src/jf/jf_net.c
		src/jf/jf_locale.c
		src/jf/jf_vdec_probe.c
		src/jf/jf_audio_probe.c
		src/jf/jf_hdrlab.cpp
		src/jf/jf_hwdec.cpp)
else()
	target_sources(samples PRIVATE src/port/port_stubs.cpp)
endif()
target_compile_definitions(samples PRIVATE
	VK_EXAMPLE_PS5
	"PS5_TITLE_NAME=\"${PS5_TITLE_NAME}\""
	${surface_platform}
	VK_NO_PROTOTYPES
	NDEBUG
	VK_EXAMPLE_ASSETS_DIR="${app_root}/assets/"
	VK_EXAMPLE_SHADERS_DIR="${app_root}/shaders/")
target_include_directories(samples PRIVATE
	${ROOT}/external
	${ROOT}/external/glm
	${ROOT}/external/imgui
	${ROOT}/external/tinygltf
	${ROOT}/external/ktx/include
	${ROOT}/external/ktx/other_include
	${ROOT}/base
	third_party/volk
	src
	src/jf
	${JF_DEPS_INCLUDE})
set_target_properties(samples PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON C_STANDARD 11)
# Stage 18: dav1d (ps5/tools/build-dav1d.sh) when the project has it; AV1 files are refused without it
set(JF_DAV1D_LIB ${ROOT}/vendor/dav1d-ps5/lib/libdav1d.a)
set(JF_EXTRA_LIBS)
# Stage 43: the version (the file VERSION) and the real path of the project, so the build leaves no path of this computer in the program
file(STRINGS ${ROOT}/VERSION JF_APP_VERSION_TEXT LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${ROOT}/VERSION)
target_compile_definitions(samples PRIVATE "JF_APP_VERSION=\"${JF_APP_VERSION_TEXT}\"")
get_filename_component(JF_ROOT_REAL "${ROOT}" REALPATH)
# Stage 24: ps5/tools/build-release.sh puts a .release marker in the project; a release build never reads config.h (jf_config.h)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${ROOT}/.release)
if(EXISTS ${ROOT}/.release)
	target_compile_definitions(samples PRIVATE JF_RELEASE)
	message(STATUS "Release build: no built-in server or login")
endif()
if(EXISTS ${JF_DAV1D_LIB} AND NOT JF_ANDROID)
	target_compile_definitions(samples PRIVATE JF_HAVE_DAV1D)
	target_include_directories(samples PRIVATE ${ROOT}/vendor/dav1d-ps5/include)
	set(JF_EXTRA_LIBS ${JF_DAV1D_LIB})
	message(STATUS "AV1: dav1d found in vendor/dav1d-ps5")
else()
	message(STATUS "AV1: no vendor/dav1d-ps5 (run ps5/tools/build-dav1d.sh)")
endif()
# Stage 45: mbedTLS (ps5/tools/build-mbedtls.sh) for https; without it an https address is refused with a message
set(JF_MBEDTLS_DIR ${ROOT}/vendor/mbedtls-ps5)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${JF_MBEDTLS_DIR}/lib/libmbedtls.a)
if(EXISTS ${JF_MBEDTLS_DIR}/lib/libmbedtls.a AND NOT JF_ANDROID)
	target_compile_definitions(samples PRIVATE JF_HAVE_MBEDTLS)
	target_include_directories(samples PRIVATE ${JF_MBEDTLS_DIR}/include)
	list(APPEND JF_EXTRA_LIBS ${JF_MBEDTLS_DIR}/lib/libmbedtls.a ${JF_MBEDTLS_DIR}/lib/libmbedx509.a ${JF_MBEDTLS_DIR}/lib/libmbedcrypto.a)
	message(STATUS "https: mbedTLS found in vendor/mbedtls-ps5")
else()
	message(STATUS "https: no vendor/mbedtls-ps5 (run ps5/tools/build-mbedtls.sh)")
endif()
set_source_files_properties(src/jf/http_client.c src/jf/jellyfin.c src/jf/capabilities.c PROPERTIES COMPILE_OPTIONS "-w")
# Every unit sees volk's declarations first: the Vulkan commands are volk's
# pointers, filled from the RADV linked into the title.
# -fno-omit-frame-pointer: the console's crash backtraces are frame-pointer walks.
target_compile_options(samples PRIVATE
	-O2 -g1 -ffunction-sections -fdata-sections -fno-omit-frame-pointer "-ffile-prefix-map=${JF_ROOT_REAL}=."
	"SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/third_party/volk/volk.h")

# The UI module, when the title has it: PS5_VKHomebrewUI's kit, GPL-3.0-or-later
# (ui/README.md). Without ps5/ui/ nothing of it is built.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/ui/ui.cmake)
	include(ui/ui.cmake)
else()
	file(REMOVE ${CMAKE_BINARY_DIR}/ui.txt)
endif()

if(JF_ANDROID)
	target_include_directories(samples PRIVATE ${ROOT}/android ${NDK_GLUE} ${JF_DEPS_INCLUDE})
	target_compile_definitions(samples PRIVATE JF_HAVE_DAV1D JF_HAVE_MBEDTLS)
	target_compile_options(samples PRIVATE -U_FORTIFY_SOURCE)
	set_target_properties(samples PROPERTIES POSITION_INDEPENDENT_CODE ON)
	add_library(mortalfin SHARED $<TARGET_OBJECTS:samples>)
	set(deps ${JF_DEPS_INCLUDE}/../lib)
	set(wrap)
	foreach(call fopen open opendir stat access mkdir chmod remove unlink rename)
		list(APPEND wrap "-Wl,--wrap=${call}")
	endforeach()
	target_link_options(mortalfin PRIVATE ${wrap} -u ANativeActivity_onCreate -Wl,--gc-sections -Wl,-Bsymbolic -Wl,-z,max-page-size=16384 -Wl,--exclude-libs,ALL)
	target_link_libraries(mortalfin PRIVATE ${deps}/libavformat.a ${deps}/libavcodec.a ${deps}/libswscale.a ${deps}/libswresample.a
		${deps}/libavutil.a ${deps}/libdav1d.a ${deps}/libjson-c.a ${deps}/libmbedtls.a ${deps}/libmbedx509.a ${deps}/libmbedcrypto.a
		android log aaudio mediandk z m dl)
	return()
endif()

if(PS5_HOST_REFERENCE)
	add_executable(ps5-samples-host $<TARGET_OBJECTS:samples>)
	target_link_libraries(ps5-samples-host PRIVATE avformat avcodec swscale swresample avutil dav1d json-c dl pthread)
	return()
endif()

# Link, sign and package: the title folder in dist/<TITLE_ID>/
add_custom_command(
	OUTPUT ${CMAKE_BINARY_DIR}/eboot.elf
	COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tools/link-title.sh ${CMAKE_BINARY_DIR} ${PS5_VULKAN_DIR} ${PS5_PAYLOAD_SDK} "$<TARGET_OBJECTS:samples>" ${CMAKE_CURRENT_SOURCE_DIR}/src/jf/lib/libjf_deps.a ${JF_EXTRA_LIBS}
	DEPENDS samples "$<TARGET_OBJECTS:samples>" ${CMAKE_CURRENT_SOURCE_DIR}/src/jf/lib/libjf_deps.a ${JF_EXTRA_LIBS} ${CMAKE_CURRENT_SOURCE_DIR}/tools/link-title.sh
	COMMAND_EXPAND_LISTS
	VERBATIM)
add_custom_target(title ALL DEPENDS ${CMAKE_BINARY_DIR}/eboot.elf)
