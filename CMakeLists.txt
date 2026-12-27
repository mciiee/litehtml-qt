cmake_minimum_required(VERSION 3.16)

project(litehtml-qt VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release)
endif()

option(LITEHTML_QT_BUILD_DEMO "Build the demo application" ON)

# The vendored litehtml library (with its bundled gumbo HTML parser).
add_subdirectory(lib/litehtml)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui Widgets Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Widgets Network)

# The Qt binding: QDocumentContainer (the litehtml container backend) and the
# LiteHtmlWidget view.
add_library(litehtml-qt STATIC
	src/litehtml.cpp
	src/html_widget.cpp
)
target_include_directories(litehtml-qt PUBLIC
	$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
)
target_link_libraries(litehtml-qt PUBLIC
	litehtml
	Qt${QT_VERSION_MAJOR}::Core
	Qt${QT_VERSION_MAJOR}::Gui
	Qt${QT_VERSION_MAJOR}::Widgets
	Qt${QT_VERSION_MAJOR}::Network
)

if(MSVC)
	target_compile_options(litehtml-qt PRIVATE /W4 /permissive-)
else()
	target_compile_options(litehtml-qt PRIVATE -Wall -Wextra)
endif()

if(LITEHTML_QT_BUILD_DEMO)
	add_executable(litehtml-qt-demo src/main.cpp)
	target_link_libraries(litehtml-qt-demo PRIVATE litehtml-qt)
endif()

# Headless tests (run with the offscreen platform).
option(LITEHTML_QT_BUILD_TESTS "Build the headless tests" ON)
if(LITEHTML_QT_BUILD_TESTS)
	enable_testing()

	add_executable(render-direct tests/render_direct.cpp)
	target_link_libraries(render-direct PRIVATE litehtml-qt)
	add_test(NAME render-direct
		COMMAND render-direct ${CMAKE_CURRENT_BINARY_DIR}/render-direct.png)
	set_tests_properties(render-direct PROPERTIES
		ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

	add_executable(interaction-test tests/interaction_test.cpp)
	target_link_libraries(interaction-test PRIVATE litehtml-qt)
	add_test(NAME interaction-test
		COMMAND interaction-test ${CMAKE_CURRENT_SOURCE_DIR}/tests/sample.html)
	set_tests_properties(interaction-test PROPERTIES
		ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

	add_executable(feature-test tests/feature_test.cpp)
	target_link_libraries(feature-test PRIVATE litehtml-qt)
	add_test(NAME feature-test
		COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_feature_test.sh
			$<TARGET_FILE:feature-test> ${CMAKE_CURRENT_SOURCE_DIR})
	set_tests_properties(feature-test PROPERTIES
		ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
