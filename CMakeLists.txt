cmake_minimum_required(VERSION 3.19)
project(rcaiman_projects LANGUAGES CXX)
include(CTest)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets LinguistTools)

set(YAML_CPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/yaml-cpp-0.8.0)

# Locate a library installed via MSYS2 / MinGW64 on Windows.
macro(find_msys2_library TARGET_NAME HEADER_FILE LIBRARY_FILE)
    if(WIN32)
        find_path(${TARGET_NAME}_INCLUDE_DIR ${HEADER_FILE}
            PATHS "C:/msys64/mingw64/include"
            NO_DEFAULT_PATH
        )
        find_library(${TARGET_NAME}_LIBRARY ${LIBRARY_FILE}
            PATHS "C:/msys64/mingw64/lib"
            NO_DEFAULT_PATH
        )
        if(NOT ${TARGET_NAME}_INCLUDE_DIR OR NOT ${TARGET_NAME}_LIBRARY)
            find_path(${TARGET_NAME}_INCLUDE_DIR ${HEADER_FILE})
            find_library(${TARGET_NAME}_LIBRARY ${LIBRARY_FILE})
        endif()
        if(NOT ${TARGET_NAME}_INCLUDE_DIR OR NOT ${TARGET_NAME}_LIBRARY)
            message(FATAL_ERROR "Cannot find ${TARGET_NAME}.\n"
                "Install via MSYS2: pacman -S mingw-w64-x86_64-${LIBRARY_FILE}")
        endif()
        add_library(${TARGET_NAME} UNKNOWN IMPORTED)
        set_target_properties(${TARGET_NAME} PROPERTIES
            IMPORTED_LOCATION "${${TARGET_NAME}_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${${TARGET_NAME}_INCLUDE_DIR}"
        )
    else()
        find_package(${TARGET_NAME} REQUIRED)
    endif()
endmacro()

# TIFF: #include <tiffio.h> → tiffio.h is directly in mingw64/include/
find_msys2_library(TIFF tiffio.h tiff)
# LibRaw: #include <libraw/libraw.h> → search for libraw/libraw.h in mingw64/include/
find_msys2_library(LibRaw libraw/libraw.h raw_r)

qt_standard_project_setup()
set(CMAKE_AUTORCC ON)

qt_add_executable(rcaiman_projects
    WIN32 MACOSX_BUNDLE
    main.cpp
    inputdiagnostics.h inputdiagnostics.cpp
    apptheme.h apptheme.cpp
    apppreferences.h apppreferences.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
    imageviewer.h imageviewer.cpp
    viewersplitter.h viewersplitter.cpp
    measurementradiuscontrol.h measurementradiuscontrol.cpp
    navigatorwindow.h navigatorwindow.cpp
    comparisonwindow.h comparisonwindow.cpp
    imagelayer.h imagelayer.cpp
    layer.h layer.cpp
    layerstyle.h
    layerpropertieswidget.h layerpropertieswidget.cpp
    layermanager.h layermanager.cpp
    layersdock.h layersdock.cpp
    imagelayerpropertieswidget.h imagelayerpropertieswidget.cpp
    intervalcolordialog.h intervalcolordialog.cpp
    pointcollection.h pointcollection.cpp
    pointcsvcreationdialog.h pointcsvcreationdialog.cpp
    pointgridcreationdialog.h pointgridcreationdialog.cpp
    pointitem.h pointitem.cpp
    pointlayer.h pointlayer.cpp
    pointlayerpropertieswidget.h pointlayerpropertieswidget.cpp
    pointattributetablemodel.h pointattributetablemodel.cpp
    pointattributetablewindow.h pointattributetablewindow.cpp
    histogramdock.h histogramdock.cpp
    previewdock.h previewdock.cpp
    project.h project.cpp
    projectfilesystemmodel.h projectfilesystemmodel.cpp
    projectfileopenpolicy.h projectfileopenpolicy.cpp
    projectfiledeletion.h projectfiledeletion.cpp
    projectcleandialog.h projectcleandialog.cpp
    projectcleanupdialog.h projectcleanupdialog.cpp
    newprojectdialog.h newprojectdialog.cpp
    rasterdata.h rasterdata.cpp
    rasterrenderer.h rasterrenderer.cpp
    tiffreader.h tiffreader.cpp
    tiffwriter.h tiffwriter.cpp
    pgmreader.h pgmreader.cpp
    rawreader.h rawreader.cpp
    collectiondialog.h collectiondialog.cpp
    collectioneditdialog.h collectioneditdialog.cpp
    collectionappearance.h collectionappearance.cpp
    collectioncontract.h collectioncontract.cpp
    collectiongraphdialog.h collectiongraphdialog.cpp
    collectionautoload.h collectionautoload.cpp
    collectionstylefile.h collectionstylefile.cpp
    collectionstyledialog.h collectionstyledialog.cpp
    metadataregistry.h metadataregistry.cpp
    metadatarulesdialog.h metadatarulesdialog.cpp
    registryvalidationdialog.h registryvalidationdialog.cpp
    collectionvalidation.h collectionvalidation.cpp
    collectionvalidationdialog.h collectionvalidationdialog.cpp
    acquisitionmetadata.h acquisitionmetadata.cpp
    legacyjpegimportdialog.h legacyjpegimportdialog.cpp
    legacyjpegimporter.h legacyjpegimporter.cpp
    hspimportdialog.h hspimportdialog.cpp
    hspprojectimporter.h hspprojectimporter.cpp
    hspcameraconfig.h hspcameraconfig.cpp
    exampleprojectsdialog.h exampleprojectsdialog.cpp
    shortcuttext.h shortcuttext.cpp
    thirdpartylicensesdialog.h thirdpartylicensesdialog.cpp
    licenses.qrc
    templates.qrc
    resources.qrc
)

if(WIN32)
    target_sources(rcaiman_projects PRIVATE
        assets/branding/rcaiman-projects.rc
    )
endif()

set_target_properties(rcaiman_projects PROPERTIES
    OUTPUT_NAME "rcaiman-projects"
)

target_include_directories(rcaiman_projects
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_definitions(rcaiman_projects PRIVATE
    EXAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets/examples"
)

qt_add_translations(
    TARGETS rcaiman_projects
    TS_FILES rcaiman_projects_es_AR.ts
)

target_link_libraries(rcaiman_projects
    PRIVATE
        Qt::Core
        Qt::Widgets
        TIFF
        LibRaw
        yaml-cpp
)

if(WIN32)
    set(EXIFTOOL_BUNDLE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tools/exiftool/windows")
elseif(APPLE)
    set(EXIFTOOL_BUNDLE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tools/exiftool/unix")
else()
    set(EXIFTOOL_BUNDLE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tools/exiftool/unix")
endif()

if(APPLE)
    set(EXIFTOOL_RUNTIME_DIR "$<TARGET_BUNDLE_DIR:rcaiman_projects>/Contents/Resources/exiftool")
else()
    set(EXIFTOOL_RUNTIME_DIR "$<TARGET_FILE_DIR:rcaiman_projects>/tools/exiftool")
endif()

add_custom_command(TARGET rcaiman_projects POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${EXIFTOOL_BUNDLE_SOURCE_DIR}"
        "${EXIFTOOL_RUNTIME_DIR}"
)
# Examples are editable assets, not linker inputs. Mirror them on every build,
# including builds where the executable is already up to date.
add_custom_target(rcaiman_sync_examples
    COMMAND ${CMAKE_COMMAND}
        "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/assets/examples"
        "-DDESTINATION=$<TARGET_FILE_DIR:rcaiman_projects>/examples"
        "-DBUILD_ROOT=${CMAKE_CURRENT_BINARY_DIR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/SyncExamples.cmake"
    COMMENT "Synchronizing bundled example projects"
    VERBATIM
)
add_dependencies(rcaiman_projects rcaiman_sync_examples)

if(WIN32)
    set(MSYS2_RUNTIME_DIR "C:/msys64/mingw64/bin")
    set(MSYS2_RUNTIME_DLL_NAMES
        libraw_r-25.dll
        libtiff-6.dll
        libdeflate.dll
        libjbig-0.dll
        libjpeg-8.dll
        libLerc.dll
        liblzma-5.dll
        libwebp-7.dll
        libsharpyuv-0.dll
        zlib1.dll
        libzstd.dll
        libgomp-1.dll
        liblcms2-2.dll
        libwinpthread-1.dll
    )
    set(MSYS2_RUNTIME_DLLS)
    foreach(DLL_NAME IN LISTS MSYS2_RUNTIME_DLL_NAMES)
        list(APPEND MSYS2_RUNTIME_DLLS
            "${MSYS2_RUNTIME_DIR}/${DLL_NAME}")
        add_custom_command(TARGET rcaiman_projects POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${MSYS2_RUNTIME_DIR}/${DLL_NAME}"
                "$<TARGET_FILE_DIR:rcaiman_projects>"
        )
    endforeach()
endif()

if(BUILD_TESTING)
    add_test(NAME examples_sync_tests
        COMMAND ${CMAKE_COMMAND}
            "-DSYNC_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/cmake/SyncExamples.cmake"
            "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/examples-sync-tests"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/examples_sync_tests.cmake"
    )
    add_executable(hspcameraconfig_tests
        tests/hspcameraconfig_tests.cpp
        hspcameraconfig.h hspcameraconfig.cpp
        templates.qrc
    )
    target_include_directories(hspcameraconfig_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(hspcameraconfig_tests PRIVATE
        HSP_CONFIG_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data/hsp_configs"
    )
    target_link_libraries(hspcameraconfig_tests PRIVATE Qt::Core)
    add_test(NAME hspcameraconfig_tests COMMAND hspcameraconfig_tests)
    find_program(HSP_TEMPLATE_RSCRIPT NAMES Rscript Rscript.exe
        HINTS "C:/Program Files/R/R-4.5.1/bin")
    if(HSP_TEMPLATE_RSCRIPT)
        add_test(NAME hspcameraconfig_r_template_tests
            COMMAND "${HSP_TEMPLATE_RSCRIPT}" --vanilla
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/hspcameraconfig_template_tests.R"
                "$<TARGET_FILE:hspcameraconfig_tests>"
        )
    endif()
    add_executable(projectfileopenpolicy_tests
        tests/projectfileopenpolicy_tests.cpp
        projectfileopenpolicy.h projectfileopenpolicy.cpp
    )
    target_include_directories(projectfileopenpolicy_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(projectfileopenpolicy_tests PRIVATE Qt::Core)
    add_test(NAME projectfileopenpolicy_tests COMMAND projectfileopenpolicy_tests)

    add_executable(projectfiledeletion_tests
        tests/projectfiledeletion_tests.cpp
        projectfiledeletion.h projectfiledeletion.cpp
    )
    target_include_directories(projectfiledeletion_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(projectfiledeletion_tests PRIVATE Qt::Core)
    add_test(NAME projectfiledeletion_tests COMMAND projectfiledeletion_tests)

    add_executable(thirdpartylicenses_tests
        tests/thirdpartylicenses_tests.cpp
        thirdpartylicensesdialog.h thirdpartylicensesdialog.cpp
        licenses.qrc
    )
    target_include_directories(thirdpartylicenses_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(thirdpartylicenses_tests PRIVATE Qt::Widgets)
    add_test(NAME thirdpartylicenses_tests COMMAND thirdpartylicenses_tests)
    set_tests_properties(thirdpartylicenses_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 30
    )

    add_executable(imageviewer_measurement_tests
        tests/imageviewer_measurement_tests.cpp
        inputdiagnostics.h inputdiagnostics.cpp
        navigatorwindow.h navigatorwindow.cpp
        comparisonwindow.h comparisonwindow.cpp
        pointattributetablemodel.h pointattributetablemodel.cpp
        pointattributetablewindow.h pointattributetablewindow.cpp
        measurementradiuscontrol.h measurementradiuscontrol.cpp
        imageviewer.h imageviewer.cpp
        viewersplitter.h viewersplitter.cpp
        imagelayer.h imagelayer.cpp
        layer.h layer.cpp
        layermanager.h layermanager.cpp
        pointlayer.h pointlayer.cpp
        pointitem.h pointitem.cpp
        pointcollection.h pointcollection.cpp
        apppreferences.h apppreferences.cpp
        rasterdata.h rasterdata.cpp
        rasterrenderer.h rasterrenderer.cpp
        tiffreader.h tiffreader.cpp
        tiffwriter.h tiffwriter.cpp
    )
    target_include_directories(imageviewer_measurement_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(imageviewer_measurement_tests PRIVATE Qt::Widgets TIFF)
    add_test(NAME imageviewer_measurement_tests COMMAND imageviewer_measurement_tests)
    set_tests_properties(imageviewer_measurement_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 30
    )

    add_executable(inputdiagnostics_tests
        tests/inputdiagnostics_tests.cpp
        inputdiagnostics.h inputdiagnostics.cpp
    )
    target_include_directories(inputdiagnostics_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(inputdiagnostics_tests PRIVATE Qt::Widgets)
    add_test(NAME inputdiagnostics_disabled_tests COMMAND inputdiagnostics_tests --input-diagnostics-not-enabled)
    add_test(NAME inputdiagnostics_enabled_tests COMMAND inputdiagnostics_tests --input-diagnostics)
    set_tests_properties(inputdiagnostics_disabled_tests inputdiagnostics_enabled_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 15
    )

    add_executable(apptheme_tests
        apptheme_tests.cpp
        apptheme.h apptheme.cpp
    )
    target_link_libraries(apptheme_tests PRIVATE Qt::Widgets)
    add_test(NAME apptheme_tests COMMAND apptheme_tests)

    add_executable(metadataregistry_tests
        metadataregistry_tests.cpp
        collectiongraph_tests.cpp
        tests/collectionvalidationdialog_tests.cpp
        tests/layersdock_tests.cpp
        tests/threecolors_tests.cpp
        collectionstyledialog.h collectionstyledialog.cpp
        histogramdock.h histogramdock.cpp
        layersdock.h layersdock.cpp
        layerpropertieswidget.h layerpropertieswidget.cpp
        imagelayerpropertieswidget.h imagelayerpropertieswidget.cpp
        intervalcolordialog.h intervalcolordialog.cpp
        pointlayerpropertieswidget.h pointlayerpropertieswidget.cpp
        imagelayer.h imagelayer.cpp
        layer.h layer.cpp
        layermanager.h layermanager.cpp
        pointlayer.h pointlayer.cpp
        pointitem.h pointitem.cpp
        pointcollection.h pointcollection.cpp
        apppreferences.h apppreferences.cpp
        rasterrenderer.h rasterrenderer.cpp
        collectionvalidationdialog.h collectionvalidationdialog.cpp
        collectiongraphdialog.h collectiongraphdialog.cpp
        collectionappearance.h collectionappearance.cpp
        tests/metadataregistry_fixtures.qrc
        metadataregistry.h metadataregistry.cpp
        collectionvalidation.h collectionvalidation.cpp
        collectionautoload.h collectionautoload.cpp
        collectioncontract.h collectioncontract.cpp
        project.h project.cpp
        acquisitionmetadata.h acquisitionmetadata.cpp
        collectionstylefile.h collectionstylefile.cpp
        hspprojectimporter.h hspprojectimporter.cpp
        pgmreader.h pgmreader.cpp
        rasterdata.h rasterdata.cpp
        rawreader.h rawreader.cpp
        tiffreader.h tiffreader.cpp
        tiffwriter.h tiffwriter.cpp
        templates.qrc
    )
    target_link_libraries(metadataregistry_tests PRIVATE
        Qt::Core
        Qt::Widgets
        TIFF
        LibRaw
        yaml-cpp
    )
    add_custom_command(TARGET metadataregistry_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${EXIFTOOL_BUNDLE_SOURCE_DIR}"
            "$<TARGET_FILE_DIR:metadataregistry_tests>/tools/exiftool"
    )
    add_test(NAME metadataregistry_tests COMMAND metadataregistry_tests)
    add_test(NAME collectiongraph_tests COMMAND metadataregistry_tests --collection-graph)
    add_test(NAME collectionvalidationdialog_tests COMMAND metadataregistry_tests --collection-validation)
    add_test(NAME layersdock_tests COMMAND metadataregistry_tests --layers-dock)
    add_test(NAME threecolors_tests COMMAND metadataregistry_tests --three-colors)
    set_tests_properties(threecolors_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 30
    )
    set_tests_properties(layersdock_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 30
    )
    set_tests_properties(collectionvalidationdialog_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 60
    )
    set_tests_properties(collectiongraph_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 30
    )

    add_executable(pointcollection_tests
        pointcollection_tests.cpp
        pointcollection.h pointcollection.cpp
    )
    target_link_libraries(pointcollection_tests PRIVATE Qt::Core)
    add_test(NAME pointcollection_tests COMMAND pointcollection_tests)

    add_executable(pointcollection_fixture_tests
        tests/pointcollection_fixture_tests.cpp
        pointcollection.h pointcollection.cpp
    )
    target_include_directories(pointcollection_fixture_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(pointcollection_fixture_tests PRIVATE Qt::Core)
    target_compile_definitions(pointcollection_fixture_tests PRIVATE
        POINT_FIXTURE_PATH="${CMAKE_CURRENT_SOURCE_DIR}/tests/data/points_v3_numeric.csv"
    )
    add_test(NAME pointcollection_fixture_tests COMMAND pointcollection_fixture_tests)

    add_executable(collectioncontract_tests
        collectioncontract_tests.cpp
        collectioncontract.h collectioncontract.cpp
    )
    target_link_libraries(collectioncontract_tests PRIVATE Qt::Core)
    add_test(NAME collectioncontract_tests COMMAND collectioncontract_tests)

    set(POINT_TESTS
        pointcollection_tests
        pointcollection_fixture_tests
        collectioncontract_tests
    )
    find_program(RSCRIPT_EXECUTABLE NAMES Rscript Rscript.exe)
    if(RSCRIPT_EXECUTABLE)
        add_test(NAME pointcollection_r_roundtrip_tests
            COMMAND "${RSCRIPT_EXECUTABLE}" --vanilla
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/pointcollection_fixture_roundtrip.R"
                "$<TARGET_FILE:pointcollection_fixture_tests>"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/points_v3_numeric.csv"
        )
        list(APPEND POINT_TESTS pointcollection_r_roundtrip_tests)
    endif()
    if(WIN32)
        set_tests_properties(imageviewer_measurement_tests thirdpartylicenses_tests
            inputdiagnostics_disabled_tests inputdiagnostics_enabled_tests PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${Qt6_DIR}/../../../plugins/platforms"
            ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:${Qt6_DIR}/../../../bin;PATH=path_list_prepend:C:/Qt/Tools/mingw1310_64/bin;PATH=path_list_prepend:C:/msys64/mingw64/bin"
        )
        set_tests_properties(apptheme_tests PROPERTIES
            ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:${Qt6_DIR}/../../../bin;PATH=path_list_prepend:C:/Qt/Tools/mingw1310_64/bin"
        )
        set_tests_properties(metadataregistry_tests collectionvalidationdialog_tests layersdock_tests threecolors_tests PROPERTIES
            ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:${Qt6_DIR}/../../../bin;PATH=path_list_prepend:C:/Qt/Tools/mingw1310_64/bin;PATH=path_list_prepend:C:/msys64/mingw64/bin"
        )
        set_tests_properties(${POINT_TESTS} projectfileopenpolicy_tests projectfiledeletion_tests hspcameraconfig_tests PROPERTIES
            ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:${Qt6_DIR}/../../../bin;PATH=path_list_prepend:C:/Qt/Tools/mingw1310_64/bin"
        )
        if(HSP_TEMPLATE_RSCRIPT)
            set_tests_properties(hspcameraconfig_r_template_tests PROPERTIES
                ENVIRONMENT_MODIFICATION
                    "PATH=path_list_prepend:${Qt6_DIR}/../../../bin;PATH=path_list_prepend:C:/Qt/Tools/mingw1310_64/bin")
        endif()
    endif()
endif()

install(TARGETS rcaiman_projects
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
if(APPLE)
    install(DIRECTORY ${EXIFTOOL_BUNDLE_SOURCE_DIR}/
        DESTINATION rcaiman_projects.app/Contents/Resources/exiftool
    )
else()
    install(DIRECTORY ${EXIFTOOL_BUNDLE_SOURCE_DIR}/
        DESTINATION ${CMAKE_INSTALL_BINDIR}/tools/exiftool
    )
endif()
install(DIRECTORY assets/examples
    DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES THIRD_PARTY_NOTICES.md COPYING
    DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(DIRECTORY assets/licenses
    DESTINATION ${CMAKE_INSTALL_BINDIR}
)
if(WIN32)
    install(FILES ${MSYS2_RUNTIME_DLLS}
        DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()

# Some Qt installations have an empty unversioned tool alias. Use the real
# versioned executable from the same kit without changing the Qt installation.
if(WIN32 AND TARGET Qt6::windeployqt)
    get_target_property(DEPLOY_TOOL_CONFIGS Qt6::windeployqt IMPORTED_CONFIGURATIONS)
    foreach(TOOL_CONFIG IN LISTS DEPLOY_TOOL_CONFIGS)
        get_target_property(DEPLOY_TOOL Qt6::windeployqt IMPORTED_LOCATION_${TOOL_CONFIG})
        if(EXISTS "${DEPLOY_TOOL}")
            file(SIZE "${DEPLOY_TOOL}" DEPLOY_TOOL_SIZE)
            if(DEPLOY_TOOL_SIZE EQUAL 0)
                get_filename_component(DEPLOY_TOOL_DIRECTORY "${DEPLOY_TOOL}" DIRECTORY)
                set(VERSIONED_DEPLOY_TOOL "${DEPLOY_TOOL_DIRECTORY}/windeployqt6.exe")
                if(NOT EXISTS "${VERSIONED_DEPLOY_TOOL}")
                    message(FATAL_ERROR "Repair the Qt deployment tools: ${DEPLOY_TOOL} is empty")
                endif()
                file(SIZE "${VERSIONED_DEPLOY_TOOL}" VERSIONED_DEPLOY_TOOL_SIZE)
                if(VERSIONED_DEPLOY_TOOL_SIZE EQUAL 0)
                    message(FATAL_ERROR "Repair the Qt deployment tools: both executable aliases are empty")
                endif()
                set_property(TARGET Qt6::windeployqt PROPERTY
                    IMPORTED_LOCATION_${TOOL_CONFIG} "${VERSIONED_DEPLOY_TOOL}")
                message(STATUS "Using Qt deployment tool: ${VERSIONED_DEPLOY_TOOL}")
            endif()
        endif()
    endforeach()
endif()

qt_generate_deploy_app_script(
    TARGET rcaiman_projects
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
