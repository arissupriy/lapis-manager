cmake_minimum_required(VERSION 3.22)

project(lapis-manager VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)
find_package(BayuToolkit CONFIG REQUIRED)
find_program(GO_EXECUTABLE go REQUIRED)

set(catalog "${CMAKE_CURRENT_SOURCE_DIR}/importer/images.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${catalog}")
file(READ "${catalog}" image_metadata)
string(JSON SYSTEM_ARCHIVE GET "${image_metadata}" system filename)
string(JSON SYSTEM_DOWNLOAD GET "${image_metadata}" system url)
string(JSON VENDOR_ARCHIVE GET "${image_metadata}" vendor filename)
string(JSON VENDOR_DOWNLOAD GET "${image_metadata}" vendor url)
configure_file(src/image_catalog.h.in image_catalog.h @ONLY)
configure_file(data/org.lapis-manager.import.policy.in org.lapis-manager.import.policy @ONLY)

set(importer "${CMAKE_CURRENT_BINARY_DIR}/lapis-manager-import")
add_custom_command(
    OUTPUT "${importer}"
    COMMAND "${CMAKE_COMMAND}" -E env CGO_ENABLED=0 GOTOOLCHAIN=local
        "${GO_EXECUTABLE}" build -mod=readonly -trimpath -o "${importer}" .
    DEPENDS importer/go.mod importer/go.sum importer/main.go importer/install.go "${catalog}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/importer"
    VERBATIM
)
add_custom_target(lapis-manager-image-importer DEPENDS "${importer}")

add_executable(${PROJECT_NAME}
    src/main.cpp src/design.cpp src/doctor_page.cpp src/import_page.cpp src/apps_page.cpp src/app_catalog.cpp src/app_shortcut.cpp
    src/runtime_controller.cpp src/runtime_page.cpp src/display_page.cpp src/display_settings.cpp
    src/diagnostics_page.cpp src/debug_page.cpp src/binder_arguments.cpp src/access_page.cpp src/access_details.cpp
    src/monitor_page.cpp src/monitor_metrics.cpp src/active_apps_view.cpp src/active_apps_metrics.cpp src/app_details_dialog.cpp
    src/window_presets.cpp
)
add_dependencies(${PROJECT_NAME} lapis-manager-image-importer)
target_include_directories(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_20)
set_target_properties(${PROJECT_NAME} PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(${PROJECT_NAME} PRIVATE LAPIS_MANAGER_VERSION="${PROJECT_VERSION}")
target_link_libraries(${PROJECT_NAME} PRIVATE Bayu::Toolkit)

add_executable(lapis-manager-tray
    src/tray_main.cpp src/tray_notification.cpp src/tray_windows.cpp src/runtime_controller.cpp src/monitor_metrics.cpp)
target_compile_features(lapis-manager-tray PRIVATE cxx_std_20)
set_target_properties(lapis-manager-tray PROPERTIES CXX_EXTENSIONS OFF)
target_link_libraries(lapis-manager-tray PRIVATE Bayu::ToolkitBase)
add_dependencies(${PROJECT_NAME} lapis-manager-tray)

include(CTest)
if(BUILD_TESTING)
    add_executable(runtime-controller-test tests/runtime_controller_test.cpp src/runtime_controller.cpp)
    target_include_directories(runtime-controller-test PRIVATE src)
    target_compile_features(runtime-controller-test PRIVATE cxx_std_20)
    set_target_properties(runtime-controller-test PROPERTIES CXX_EXTENSIONS OFF)
    target_link_libraries(runtime-controller-test PRIVATE Bayu::ToolkitBase)
    add_test(NAME runtime-controller COMMAND runtime-controller-test)

    add_executable(app-catalog-test tests/app_catalog_test.cpp src/app_catalog.cpp)
    target_include_directories(app-catalog-test PRIVATE src)
    target_compile_features(app-catalog-test PRIVATE cxx_std_20)
    set_target_properties(app-catalog-test PROPERTIES CXX_EXTENSIONS OFF)
    add_test(NAME app-catalog COMMAND app-catalog-test)

    add_executable(app-shortcut-test tests/app_shortcut_test.cpp src/app_shortcut.cpp)
    target_include_directories(app-shortcut-test PRIVATE src)
    target_compile_features(app-shortcut-test PRIVATE cxx_std_20)
    set_target_properties(app-shortcut-test PROPERTIES CXX_EXTENSIONS OFF)
    target_link_libraries(app-shortcut-test PRIVATE Bayu::ToolkitBase)
    add_test(NAME app-shortcut COMMAND app-shortcut-test)

    add_executable(display-settings-test tests/display_settings_test.cpp src/display_settings.cpp)
    target_include_directories(display-settings-test PRIVATE src)
    target_compile_features(display-settings-test PRIVATE cxx_std_20)
    set_target_properties(display-settings-test PROPERTIES CXX_EXTENSIONS OFF)
    add_test(NAME display-settings COMMAND display-settings-test)

    add_executable(binder-arguments-test tests/binder_arguments_test.cpp src/binder_arguments.cpp)
    target_include_directories(binder-arguments-test PRIVATE src)
    target_compile_features(binder-arguments-test PRIVATE cxx_std_20)
    set_target_properties(binder-arguments-test PROPERTIES CXX_EXTENSIONS OFF)
    add_test(NAME binder-arguments COMMAND binder-arguments-test)

    add_executable(monitor-metrics-test tests/monitor_metrics_test.cpp src/monitor_metrics.cpp)
    target_include_directories(monitor-metrics-test PRIVATE src)
    target_compile_features(monitor-metrics-test PRIVATE cxx_std_20)
    set_target_properties(monitor-metrics-test PROPERTIES CXX_EXTENSIONS OFF)
    add_test(NAME monitor-metrics COMMAND monitor-metrics-test)

    add_executable(active-apps-metrics-test tests/active_apps_metrics_test.cpp src/active_apps_metrics.cpp)
    target_include_directories(active-apps-metrics-test PRIVATE src)
    target_compile_features(active-apps-metrics-test PRIVATE cxx_std_20)
    set_target_properties(active-apps-metrics-test PROPERTIES CXX_EXTENSIONS OFF)
    add_test(NAME active-apps-metrics COMMAND active-apps-metrics-test)

    add_executable(access-details-test tests/access_details_test.cpp src/access_details.cpp)
    target_include_directories(access-details-test PRIVATE src)
    target_compile_features(access-details-test PRIVATE cxx_std_20)
    set_target_properties(access-details-test PROPERTIES CXX_EXTENSIONS OFF)
    target_link_libraries(access-details-test PRIVATE Bayu::ToolkitBase)
    add_test(NAME access-details COMMAND access-details-test)

    add_executable(window-presets-test tests/window_presets_test.cpp src/window_presets.cpp)
    target_include_directories(window-presets-test PRIVATE src)
    target_compile_features(window-presets-test PRIVATE cxx_std_20)
    set_target_properties(window-presets-test PROPERTIES CXX_EXTENSIONS OFF)
    target_link_libraries(window-presets-test PRIVATE Bayu::ToolkitBase)
    add_test(NAME window-presets COMMAND window-presets-test)

    add_executable(tray-windows-test tests/tray_windows_test.cpp src/tray_windows.cpp)
    target_include_directories(tray-windows-test PRIVATE src)
    target_compile_features(tray-windows-test PRIVATE cxx_std_20)
    set_target_properties(tray-windows-test PROPERTIES CXX_EXTENSIONS OFF)
    target_link_libraries(tray-windows-test PRIVATE Bayu::ToolkitBase)
    add_test(NAME tray-windows COMMAND tray-windows-test)
endif()

install(TARGETS ${PROJECT_NAME} lapis-manager-tray RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(PROGRAMS "${importer}" DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}")
install(FILES data/lapis-manager.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/org.lapis-manager.import.policy"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/polkit-1/actions")
