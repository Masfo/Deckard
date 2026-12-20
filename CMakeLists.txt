cmake_minimum_required (VERSION 4.5)


project(deckard LANGUAGES CXX ASM_MASM)
message(STATUS "CMake version: ${CMAKE_VERSION}")

if(MSVC)
	set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
	set(CMAKE_CXX23_STANDARD_COMPILE_OPTION "/std:c++latest")
endif()

add_library(deckard STATIC)

option(DECKARD_BUILD_TESTS "Build tests" ${PROJECT_IS_TOP_LEVEL})
option(DECKARD_BUILD_EXAMPLES "Build examples" ${PROJECT_IS_TOP_LEVEL})
option(DECKARD_BUILD_TOOLS "Build tools" ${PROJECT_IS_TOP_LEVEL})
option(DECKARD_RUN_BUILDINC "Buildinc tool" ${PROJECT_IS_TOP_LEVEL})
option(DECKARD_COPY_SHADERS "Shader copy" ${PROJECT_IS_TOP_LEVEL})
option(DECKARD_TODOS "Build todos" ${PROJECT_IS_TOP_LEVEL})



# find_program(SCCACHE sccache REQUIRED)
# if(SCCACHE)
# set(CMAKE_C_COMPILER_LAUNCHER ${SCCACHE})
# set(CMAKE_CXX_COMPILER_LAUNCHER ${SCCACHE})
# set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")
# cmake_policy(SET CMP0141 NEW)
# else()
# 	message(STATUS "sccache not found — building without compiler cache")
# endif()



set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set_target_properties(deckard PROPERTIES
	CXX_STANDARD 23
	CXX_STANDARD_REQUIRED ON
	CXX_EXTENSIONS OFF
	CXX_SCAN_FOR_MODULES ON
	RUNTIME_OUTPUT_DIRECTORY                ${CMAKE_SOURCE_DIR}/bin
	RUNTIME_OUTPUT_DIRECTORY_DEBUG          ${CMAKE_SOURCE_DIR}/bin
	RUNTIME_OUTPUT_DIRECTORY_RELEASE        ${CMAKE_SOURCE_DIR}/bin
	RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO ${CMAKE_SOURCE_DIR}/bin
	ARCHIVE_OUTPUT_DIRECTORY                ${CMAKE_SOURCE_DIR}/lib
	LIBRARY_OUTPUT_DIRECTORY_DEBUG          ${CMAKE_SOURCE_DIR}/lib
	LIBRARY_OUTPUT_DIRECTORY_RELEASE        ${CMAKE_SOURCE_DIR}/lib
	PDB_NAME deckard
	PDB_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/bin/pdb"
)



#set_target_properties(deckard PROPERTIES DEBUG_POSTFIX "d")


if(MSVC)
	
	if (POLICY CMP0141)
		cmake_policy(SET CMP0141 NEW)
		set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<IF:$<AND:$<C_COMPILER_ID:MSVC>,$<CXX_COMPILER_ID:MSVC>>,$<$<CONFIG:Debug,RelWithDebInfo>:EditAndContinue>,$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>>")
	endif()


	target_compile_definitions(deckard PRIVATE 
		UNICODE 
		_UNICODE 
		NOMINMAX 
		WIN32_LEAN_AND_MEAN 
		WIN32_EXTRA_LEAN
	)
	
	# Global compile options for MSVC
	target_compile_options(deckard PRIVATE 
		$<$<COMPILE_LANGUAGE:CXX>:
			/nologo
			/Zc:preprocessor 
			/Zc:cmath
			/Zc:__cplusplus /Zc:__STDC__ 
			/utf-8
			/W4
			/EHsc
			/FS
			/diagnostics:caret
			/MP
	
		>
		$<$<COMPILE_LANGUAGE:ASM_MASM>:/nologo>
	)

	target_link_options(deckard PRIVATE 		
		/WARNUNUSEDLIBS
		/DEPENDENTLOADFLAG:0x800
	)

	#target_compile_options(deckard PRIVATE /arch:AVX2)

	set_target_properties(deckard PROPERTIES POSITION_INDEPENDENT_CODE ON)

	#set_target_properties(deckard PROPERTIES MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")

	set(RELEASE_FLAGS 
		/O2
		/Ob2
		/Oi
		/GL
		/Gy
		/GF
		/GT
	)

	target_compile_options(deckard PRIVATE
		$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CONFIG:DEBUG>>:
			/JMC
			/Od
			/GS
			/Zi
			/FS
		>

		$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CONFIG:Release>>:
		${RELEASE_FLAGS}
		>
	)


	 # Debug
	if (${CMAKE_BUILD_TYPE} MATCHES "Debug")
	
		set_target_properties(deckard PROPERTIES
			MSVC_DEBUG_INFORMATION_FORMAT "ProgramDatabase"
			MSVC_RUNTIME_LIBRARY "MultiThreadedDebug"
		)
		target_compile_definitions(deckard PRIVATE DEBUG)
		target_link_options(deckard PRIVATE /DEBUG /INCREMENTAL /ILK:${CMAKE_SOURCE_DIR}/bin/pdb/deckard.ilk)
	endif()
	
	# Release
	if (${CMAKE_BUILD_TYPE} MATCHES "Release")
	
		set_target_properties(deckard PROPERTIES
			MSVC_RUNTIME_LIBRARY "MultiThreaded"
			INTERPROCEDURAL_OPTIMIZATION TRUE
		)

		target_compile_definitions(deckard PRIVATE NDEBUG)
		
		target_link_options(deckard PRIVATE /MERGE:.pdata=.text /MERGE:.rdata=.text)
		option(DECKARD_BUILD_TESTS "Build tests" FALSE)

	endif()

	if (${CMAKE_BUILD_TYPE} MATCHES "RelWithDebInfo")
		set_target_properties(deckard PROPERTIES
			MSVC_RUNTIME_LIBRARY "MultiThreaded"
		)
	endif()


endif()


# Vulkan
find_package(Vulkan REQUIRED)
#find_package(VulkanMemoryAllocator CONFIG REQUIRED)
target_include_directories(deckard PUBLIC ${Vulkan_INCLUDE_DIRS})
target_link_libraries(deckard PRIVATE Vulkan::Vulkan)


find_program(GLSLC_EXECUTABLE glslc HINTS $ENV{VULKAN_SDK}/Bin)
if(NOT GLSLC_EXECUTABLE)
    message(FATAL_ERROR "glslc not found! Please install the Vulkan SDK or set GLSLC_EXECUTABLE manually.")
endif()


set(DECKARD_MODULES
		deckard.ixx
		$<$<CONFIG:RelWithDebInfo,Release>:buildnumber.ixx>

		$<$<CONFIG:Debug>:debug/debug.ixx>
		$<$<CONFIG:Debug>:debug/assert.ixx>
		debug/log.ixx

		$<$<CONFIG:RelWithDebInfo,Release>:debug/debug_null.ixx>
		$<$<CONFIG:RelWithDebInfo,Release>:debug/assert_null.ixx>


		$<$<PLATFORM_ID:Windows>:debug/console.ixx>
		$<$<PLATFORM_ID:Windows>:debug/debug_window.cppm>

		# File
		file/file.ixx
		file/fileMonitor.ixx
		

		# Config
		config/config.ixx

		# Math
		math/math.ixx

		math/curves.ixx
		math/ease_functions.ixx
		math/generic_vec.ixx
		math/generic_vec2.ixx
		math/generic_vec3.ixx
		math/generic_vec4.ixx
		math/math_utility.ixx
		math/matrix.ixx
		
		math/quaternion.ixx
		math/vec4_sse.ixx


		# Geometry
		geometry/geometry.ixx

		geometry/aabb.ixx
		geometry/frustum.ixx
		geometry/intersection.ixx
		geometry/line.ixx
		geometry/plane.ixx
		geometry/ray.ixx
		geometry/rect.ixx
		geometry/sphere.ixx

		# Spatial
		spatial/spatial.ixx
		spatial/hashgrid.ixx
		spatial/octree.ixx
		spatial/quadtree.ixx

		# Camera
		camera/camera3d.ixx

		# IPC
		ipc/ipc.cppm

		# Net
		net/net.ixx
		
		
			   
		# threadpool
		threadpool/threadpool.ixx

		# memorypool
		memory/memory.ixx

		memory/arena.ixx
		memory/helpers.ixx
		memory/pool.ixx


		# Utils
		utils/arrays.ixx
		utils/base_n.ixx
		utils/bytepool.ixx
		utils/callbacks.ixx
		utils/circular_buffer.ixx
		utils/colors.ixx
		utils/commandline.ixx
		utils/cpuid.ixx
		utils/function_ref.ixx
		utils/grid.ixx
		utils/hash.ixx
		utils/helpers.ixx
		utils/hmac.ixx
		utils/json.ixx
		utils/lru.ixx
		utils/random.ixx
		utils/ringbuffer.ixx
		utils/defer.ixx
		utils/serializer.ixx
		utils/sha.ixx
		utils/smallbufferobject.ixx
		utils/stringhelper.ixx
		utils/stringpool.ixx
		utils/tagged_ptr.ixx
		utils/threadutils.ixx
		utils/timers.ixx
		utils/uuid.ixx
		utils/views.ixx
		


		# Unicode
		unicode/utf8.ixx
		
		unicode/utf8_ascii.ixx
		unicode/utf8_basic_characters.ixx
		unicode/utf8_codepoints.ixx
		unicode/utf8_decode.ixx
		unicode/utf8_normalization.ixx
		unicode/utf8_scanner.ixx
		unicode/utf8_xid.ixx
		unicode/utf8string.ixx
		unicode/utf8view.ixx
		
		unicode/utf8_tables.ixx

		# Graph
		graphs/avltree.ixx
		graphs/binarytree.ixx
		
		graphs/graph.ixx
		
		# Scripting
		scripting/lexer/lexer.ixx
		scripting/parser/parser.ixx

		# App
		
		app/controller.ixx
		app/inputs.ixx
		
		app/app.ixx
		app/window.ixx
		app/renderer.ixx

		


		# Vulkan
		app/vulkan.ixx
		app/vulkan/shaders.ixx
		app/vulkan/common.ixx
		app/vulkan/mesh.ixx
		app/vulkan/light.ixx
		

		# Types
		types/allocator.ixx
		types/as.ixx
		types/bigint.ixx
		types/enum_flags.ixx
		types/helpertypes.ixx
		types/int128.ixx
		types/types.ixx

		# Image
		image/image.ixx
		image/image_common.ixx
		image/bmp.ixx
		image/png.ixx
		image/tga.ixx
		image/qoi.ixx
		image/dif.ixx

		# Compression
		compress/inflate.ixx

		# External helpers
		compress/zstd.ixx
		monocypher/monocypher.ixx

		archive/archive.ixx


		# win32
		$<$<PLATFORM_ID:Windows>:platform/platform_win32.ixx>
		$<$<PLATFORM_ID:Windows>:platform/win32.ixx>
		# $<$<PLATFORM_ID:Windows>:platform/DTE.ixx>

		# d3d11
		app/d3d11/d3d11.cppm
		app/d3d11/shaders.cppm
  )

  set(DECKARD_MODULES_IMPL

	
	app/vulkan/impl/command_buffer.cxx
	app/vulkan/impl/debug.cxx
	app/vulkan/impl/device.cxx
	app/vulkan/impl/instance.cxx
	app/vulkan/impl/pipeline.cxx
	app/vulkan/impl/surface.cxx
	app/vulkan/impl/synchronization.cxx
	app/vulkan/impl/swapchain.cxx

	debug/log-impl.cppm

  )




# $<$<PLATFORM_ID:Linux,Windows>:OpenGL::GL>
# $<$      <PLATFORM_ID:Windows> :win32/win32.ixx>
# $<$<NOT:$<PLATFORM_ID:Windows>>:file.cpp>


target_sources(deckard PRIVATE
		utils/cpuid.asm
)




target_sources(deckard
	PUBLIC
	FILE_SET CXX_MODULES FILES  ${DECKARD_MODULES}

	PRIVATE ${DECKARD_MODULES_IMPL}
)

target_include_directories(deckard PUBLIC ${CMAKE_CURRENT_LIST_DIR}/external/)

set(DECKARD_GRAPHICS_API "d3d11" CACHE STRING "Graphics backend used by the app: d3d11 or vulkan")
set_property(CACHE DECKARD_GRAPHICS_API PROPERTY STRINGS d3d11 vulkan)
if(DECKARD_GRAPHICS_API STREQUAL "d3d11")
	target_compile_definitions(deckard PRIVATE DECKARD_GRAPHICS_D3D11)
elseif(NOT DECKARD_GRAPHICS_API STREQUAL "vulkan")
	message(FATAL_ERROR "DECKARD_GRAPHICS_API must be d3d11 or vulkan, got '${DECKARD_GRAPHICS_API}'")
endif()



set(THIRD_PARTY_LIBS
	ZSTD
	monocypher
	opengl32.lib
	ws2_32
	xinput
	Comctl32.lib
	shcore.lib
	msimg32.lib # for GradientFill
	Version.lib
	d3d11.lib
	d3dcompiler.lib
	dxgi.lib
	#cpuid
   # libcpmtd.lib
   # libcmtd.lib
   # libconcrtd.lib
   # libvcruntimed.lib
   #libucrtd.lib
   #libvcruntimed.lib	
)

target_link_libraries(deckard PUBLIC ${THIRD_PARTY_LIBS})

#
target_compile_options(deckard PRIVATE
	$<$<COMPILE_LANGUAGE:CXX>:
		/wd5050  # Possible incompatible environment while importing module
		/wd5205  # delete of an abstract class with a non-virtual destructor
		/wd4324  # structure was padded due to alignment specifier

		#/wd5039  # pointer or reference to potentially throwing function passed to 'extern "C"' function under -EHc.
		#/wd5262  # implicit fall-through occurs here
		#/wd4710  # function not inlined
		#/wd4711  # function selected for automatic inline expansion
		#/wd5045  # Compiler will insert Spectre mitigation for memory load if /Qspectre switch specified
		#/wd4820  # bytes padding added after data member
		#/wd4626  # assignment operator was implicitly defined as deleted
		#/wd5027  # move assignment operator was implicitly defined as deleted
		#/wd5026  # move constructor was implicitly defined as deleted
		#/wd4061  # switch of enum is not explicitly handled by a case label
		#/wd4355  # 'this': used in base member initializer list
		#/wd4625  # copy constructor was implicitly defined as deleted
		#/wd5220  # a non-static data member with a volatile qualified type
		#/wd5204  # class has virtual functions, but its trivial destructor is not virtual
		#/wd4686  # possible change in behavior, change in UDT return calling convention
		#/wd5246  # the initialization of a subobject should be wrapped in braces
		#/wd4273  # inconsistent dll linkage
	>
)

###################################
# copy shaders to bin
if(DECKARD_COPY_SHADERS)

	set(SHADER_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/app/vulkan/shaders")
	set(D3D11_SHADER_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/app/d3d11/shaders")
	set(SHADER_DST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/bin/shaders")
	set(D3D11_SHADER_DST_DIR "${SHADER_DST_DIR}/d3d11")

	file(GLOB SHADER_FILES CONFIGURE_DEPENDS
		"${SHADER_SRC_DIR}/*.vert"
		"${SHADER_SRC_DIR}/*.frag"
		"${SHADER_SRC_DIR}/*.glsl"
	)

	file(GLOB D3D11_SHADER_FILES CONFIGURE_DEPENDS
		"${D3D11_SHADER_SRC_DIR}/*.hlsl"
	)

	add_custom_target(copy_shaders ALL
		COMMAND ${CMAKE_COMMAND} -E make_directory "${SHADER_DST_DIR}" "${D3D11_SHADER_DST_DIR}"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different ${SHADER_FILES} "${SHADER_DST_DIR}"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different ${D3D11_SHADER_FILES} "${D3D11_SHADER_DST_DIR}"
		DEPENDS ${SHADER_FILES} ${D3D11_SHADER_FILES}
		COMMENT "Copying shaders to ${SHADER_DST_DIR}"
		VERBATIM)
	add_dependencies(deckard copy_shaders)
endif()


if(DECKARD_RUN_BUILDINC)
	find_program(BUILDINC_TOOL "buildinc")
	if(BUILDINC_TOOL)
	add_custom_command(TARGET deckard
					   PRE_BUILD
					   COMMAND ${BUILDINC_TOOL} ${CMAKE_CURRENT_SOURCE_DIR}/buildnumber.ixx deckard_build -q -m 
					   WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
					   COMMENT "Increase build number"
	)
	endif()
endif()

if(DECKARD_TODOS)
	add_custom_target(todos
		COMMAND "$ENV{ComSpec}" /c "call todos.cmd >nul"
		WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
		COMMENT "Generating todos"
		VERBATIM
	)
	add_dependencies(deckard todos)
endif()

if(DECKARD_BUILD_TESTS)
	enable_testing()
	add_subdirectory(tests)
endif()


if(DECKARD_BUILD_EXAMPLES)
	#add_subdirectory(example/empty)
	add_subdirectory(example/window)
	add_subdirectory(example/threader)

	if(DECKARD_TODOS)
		add_dependencies(window todos)
		add_dependencies(threader todos)
	endif()
endif()

if(DECKARD_BUILD_TOOLS)
	add_subdirectory(tools/dbc)
	add_subdirectory(tools/utftables)

endif()



add_subdirectory(external/zstd)
add_subdirectory(external/monocypher)
