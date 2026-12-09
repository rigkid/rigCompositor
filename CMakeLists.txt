file(READ "${CMAKE_CURRENT_LIST_DIR}/pack.json" PACK_JSON)
string(JSON PACK_NAME GET "${PACK_JSON}" name)

foreach(_dep IN ITEMS rigPlotComponent rigVectorEditor)
	if(NOT TARGET ${_dep})
		if(DEFINED RIGKIT_ROOT AND NOT RIGKIT_ROOT STREQUAL "")
			set(_dir "${RIGKIT_ROOT}/packs/${_dep}")
		else()
			set(_dir "${CMAKE_SOURCE_DIR}/packs/${_dep}")
		endif()
		if(EXISTS "${_dir}/CMakeLists.txt")
			add_subdirectory("${_dir}" "${CMAKE_BINARY_DIR}/packs/${_dep}")
		endif()
	endif()
endforeach()

add_library(${PACK_NAME} STATIC
	src/rigCompositor.cpp
	src/rigCompositor.h
	src/LayerMaskOps.h
	src/Compositor.cpp
	src/Compositor.h
	src/SolidFillDrawer.cpp
	src/SolidFillDrawer.h
	src/VectorSceneRenderer.cpp
	src/VectorSceneRenderer.h
)
target_link_libraries(${PACK_NAME} PUBLIC rigkit)
target_compile_definitions(${PACK_NAME} PUBLIC RIGKIT_HAS_RIGCOMPOSITOR=1)
foreach(_dep IN ITEMS rigPlotComponent rigVectorEditor)
	if(TARGET ${_dep})
		target_link_libraries(${PACK_NAME} PUBLIC ${_dep})
	endif()
endforeach()
target_include_directories(${PACK_NAME} PUBLIC
	$<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/src>
)

if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/tools/compositor_smoke.cpp")
	add_executable(compositor_smoke "${CMAKE_CURRENT_LIST_DIR}/tools/compositor_smoke.cpp")
	target_link_libraries(compositor_smoke PRIVATE ${PACK_NAME})
	set_target_properties(compositor_smoke PROPERTIES
		RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
		RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/bin"
		RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin"
		RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_BINARY_DIR}/bin"
		RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${CMAKE_BINARY_DIR}/bin"
	)
endif()

message(STATUS "Configured pack: ${PACK_NAME} (FBO compositor + layer masks)")
