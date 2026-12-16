cmake_minimum_required(VERSION 3.21)

project(IndustrialTelemetryHost
    VERSION 0.2.0
    DESCRIPTION "Multi-Protocol Industrial Edge Telemetry Host (Pure C++17 Qt6 Widgets)"
    LANGUAGES CXX
)

# ------------------------------------------------------------------------------
# Language & Toolchain Constraints
# ------------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Strictly enforce pure C++ Qt6 Widgets UI:
# - AUTOMOC / AUTORCC enabled for Q_OBJECT signals/slots and .qrc assets
# - AUTOUIC explicitly OFF; .ui designer files and QML are forbidden
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC OFF)

option(HOST_QT_ENABLE_GRPC "Enable gRPC/Protobuf northbound transport adapter" OFF)
option(HOST_QT_BUILD_TESTS "Build unit tests under host_qt/tests" OFF)

# ------------------------------------------------------------------------------
# Dependencies (Qt6 Widgets Only - No QtQuick / QML)
# ------------------------------------------------------------------------------
find_package(Qt6 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Network
)

if(HOST_QT_ENABLE_GRPC)
    find_package(Protobuf CONFIG REQUIRED)
    find_package(gRPC CONFIG REQUIRED)
endif()

# ------------------------------------------------------------------------------
# Optional Generated Protobuf / gRPC Static Library (Isolated from Qt AUTOMOC)
# ------------------------------------------------------------------------------
set(HOST_PROTO_GEN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/generated")
set(HOST_PROTO_SOURCES
    "${HOST_PROTO_GEN_DIR}/v1/telemetry.pb.cc"
    "${HOST_PROTO_GEN_DIR}/v1/telemetry.pb.h"
    "${HOST_PROTO_GEN_DIR}/v1/telemetry.grpc.pb.cc"
    "${HOST_PROTO_GEN_DIR}/v1/telemetry.grpc.pb.h"
)

if(HOST_QT_ENABLE_GRPC AND EXISTS "${HOST_PROTO_GEN_DIR}/v1/telemetry.pb.cc")
    add_library(telemetry_proto STATIC ${HOST_PROTO_SOURCES})

    set_target_properties(telemetry_proto PROPERTIES
        AUTOMOC OFF
        AUTORCC OFF
        AUTOUIC OFF
    )

    target_compile_features(telemetry_proto PUBLIC cxx_std_17)

    target_include_directories(telemetry_proto PUBLIC
        "${HOST_PROTO_GEN_DIR}"
    )

    if(WIN32)
        target_compile_definitions(telemetry_proto PUBLIC
            WIN32_LEAN_AND_MEAN
            NOMINMAX
            _WIN32_WINNT=0x0A00
        )
    endif()

    target_link_libraries(telemetry_proto PUBLIC
        protobuf::libprotobuf
        gRPC::grpc++
    )

    if(MSVC)
        target_compile_options(telemetry_proto PRIVATE /W0 /utf-8 /Zc:__cplusplus /bigobj)
    else()
        target_compile_options(telemetry_proto PRIVATE -w)
    endif()
endif()

# ------------------------------------------------------------------------------
# Layered Source Architecture (core / datasource / models / ui / resources)
# ------------------------------------------------------------------------------
set(HOST_CORE_SOURCES
    src/core/TelemetryTypes.h
)

set(HOST_DATASOURCE_SOURCES
    src/datasource/IDataSource.h
    src/datasource/MockDataSource.h
    src/datasource/MockDataSource.cpp
    src/datasource/GatewayDataSource.h
    src/datasource/GatewayDataSource.cpp
)

set(HOST_MODELS_SOURCES
    src/models/BusFrameTableModel.h
    src/models/BusFrameTableModel.cpp
    src/models/BusFrameFilterProxyModel.h
    src/models/BusFrameFilterProxyModel.cpp
)

set(HOST_UI_SOURCES
    src/ui/TopControlBar.h
    src/ui/TopControlBar.cpp
    src/ui/VideoCanvasWidget.h
    src/ui/VideoCanvasWidget.cpp
    src/ui/AttitudeIndicatorWidget.h
    src/ui/AttitudeIndicatorWidget.cpp
    src/ui/UltrasonicRadarWidget.h
    src/ui/UltrasonicRadarWidget.cpp
    src/ui/BusMonitorWidget.h
    src/ui/BusMonitorWidget.cpp
    src/ui/AudioInteractionWidget.h
    src/ui/AudioInteractionWidget.cpp
    src/ui/SystemLogWidget.h
    src/ui/SystemLogWidget.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
)

set(HOST_RESOURCE_FILES
    resources/app.qrc
)

# ------------------------------------------------------------------------------
# Application Target
# ------------------------------------------------------------------------------
qt_add_executable(${PROJECT_NAME}
    WIN32
    src/main.cpp
    ${HOST_CORE_SOURCES}
    ${HOST_DATASOURCE_SOURCES}
    ${HOST_MODELS_SOURCES}
    ${HOST_UI_SOURCES}
    ${HOST_RESOURCE_FILES}
)

target_include_directories(${PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/datasource"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/models"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ui"
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
    QT_DISABLE_DEPRECATED_UP_TO=0x060800
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
)

if(TARGET telemetry_proto)
    target_compile_definitions(${PROJECT_NAME} PRIVATE HOST_QT_GRPC_ENABLED=1)
    target_link_libraries(${PROJECT_NAME} PRIVATE telemetry_proto)
endif()

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus)
else()
    target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(HOST_QT_BUILD_TESTS)
    enable_testing()
    # add_subdirectory(tests)
endif()
