# RepoLift — unit tests (QtTest). Every test is a small executable that compiles only the product sources it needs.
#
#   cmake -B build -G Ninja -DREPOLIFT_BUILD_TESTS=ON && cmake --build build && ctest --test-dir build --output-on-failure
#
# The tests run without a display (QT_QPA_PLATFORM=offscreen) and never touch the real home folder, the real
# KDE Wallet or the network: they create throw-away folders and repositories in the temporary directory.

find_package(Qt6 REQUIRED COMPONENTS Test)

# repolift_add_test(<name> SOURCES <files below source/> ... [RESOURCES])
function(repolift_add_test name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "RESOURCES" "" "SOURCES")
    set(files "${CMAKE_CURRENT_SOURCE_DIR}/${name}.cpp")
    foreach(source IN LISTS ARG_SOURCES)
        list(APPEND files "${PROJECT_SOURCE_DIR}/source/${source}")
    endforeach()
    qt_add_executable(${name} ${files})
    target_include_directories(${name} PRIVATE "${PROJECT_SOURCE_DIR}/source")
    target_compile_definitions(${name} PRIVATE
        PROJECT_VERSION="${PROJECT_VERSION}"
        QT_DISABLE_DEPRECATED_BEFORE=0x060000
        QT_NO_CAST_FROM_ASCII
        QT_NO_CAST_TO_ASCII
        QT_NO_CAST_FROM_BYTEARRAY
        QT_NO_FOREACH)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    target_link_libraries(${name} PRIVATE Qt6::Test Qt6::Widgets Qt6::Network Qt6::Concurrent Qt6::Svg)
    if(ARG_RESOURCES)
        # the embedded fallback icons, exactly as the program has them
        file(GLOB_RECURSE icon_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/resources/icons/*.svg")
        qt_add_resources(${name} "${name}_icons"
            PREFIX "/icons"
            BASE "${PROJECT_SOURCE_DIR}/resources/icons"
            FILES ${icon_files})
    endif()
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

repolift_add_test(tst_folderprobe
    SOURCES core/FolderProbe.cpp core/FolderProbe.hpp)

repolift_add_test(tst_explorer RESOURCES
    SOURCES
        core/FolderProbe.cpp core/IconProvider.cpp core/Settings.cpp
        ui/UiHelpers.cpp
        ui/explorer/BreadcrumbBar.cpp ui/explorer/ExplorerPanel.cpp ui/explorer/ExplorerStyle.cpp
        ui/explorer/FolderTree.cpp ui/explorer/LegendStrip.cpp ui/explorer/PlaceList.cpp
        ui/widgets/ElidedLabel.cpp ui/widgets/FlowLayout.cpp ui/widgets/ProjectStrip.cpp)

repolift_add_test(tst_palette RESOURCES
    SOURCES
        core/IconProvider.cpp core/Settings.cpp ui/UiHelpers.cpp
        ui/dialogs/CommandPalette.cpp)
