find_package(Qt6 REQUIRED COMPONENTS Widgets Svg Concurrent PrintSupport LinguistTools Test)
set(CMAKE_AUTOMOC ON)

add_library(nordcam_app STATIC document.cpp document.hpp model_parts.cpp replace.cpp viewer.cpp viewer_pick.cpp viewer.hpp mainwindow.cpp mainwindow.hpp sim_ui.cpp playback.cpp playback.hpp graphics_card.cpp graphics_card.hpp
  palette.cpp palette.hpp measure_picture.cpp turn_picture.hpp turn_picture.cpp measure_picture.hpp progress_ui.cpp progress_ui.hpp geometry_ui.cpp geometry_ui.hpp part_files.cpp part_files.hpp posted.cpp posted.hpp post_ui.cpp panels.cpp panels.hpp pick_ui.cpp pick_ui.hpp
  models_ui.cpp library.cpp library.hpp report.cpp report.hpp units.cpp units.hpp
  dialogs.cpp chuck_ui.cpp jaw_ui.cpp tool_ui.cpp mill_ui.cpp hole_ui.cpp mill_form.cpp way_ui.cpp way_ui.hpp contour_ui.cpp rough_ui.cpp surface_ui.cpp thread_ui.cpp dialogs.hpp editor.cpp editor.hpp icons.cpp icons.hpp theme.cpp theme.hpp core_texts.cpp cut_data_ui.cpp own_start.cpp own_start.hpp hole_recipe.cpp hole_recipe.hpp hole_recipe_ui.cpp hole_recipe_ui.hpp)
# What the toolpaths come from. Paths that were saved by a program with other sources are calculated again.
file(GLOB NORDCAM_CALCULATION CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/core/*.cpp ${CMAKE_SOURCE_DIR}/src/core/*.hpp ${CMAKE_SOURCE_DIR}/src/cad/*.cpp ${CMAKE_SOURCE_DIR}/src/cad/*.hpp ${CMAKE_CURRENT_SOURCE_DIR}/document.cpp)
list(SORT NORDCAM_CALCULATION)
string(REPLACE ";" "," NORDCAM_CALCULATION_LIST "${NORDCAM_CALCULATION}")
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/calculation_sum.cpp
  COMMAND ${CMAKE_COMMAND} "-DFILES=${NORDCAM_CALCULATION_LIST}" -DTO=${CMAKE_CURRENT_BINARY_DIR}/calculation_sum.cpp -P ${CMAKE_SOURCE_DIR}/tools/kildesum.cmake
  DEPENDS ${NORDCAM_CALCULATION} ${CMAKE_SOURCE_DIR}/tools/kildesum.cmake VERBATIM)
target_sources(nordcam_app PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/calculation_sum.cpp)
# Icons, fonts and the style sheet are built into the program.
file(GLOB NORDCAM_RESOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/resources/theme.qss ${CMAKE_SOURCE_DIR}/resources/icons/*.svg ${CMAKE_SOURCE_DIR}/resources/fonts/*.ttf
  ${CMAKE_SOURCE_DIR}/resources/logo/nordcam.svg ${CMAKE_SOURCE_DIR}/resources/logo/nordcam-small.svg)
qt_add_resources(nordcam_app nordcam_resources PREFIX / BASE ${CMAKE_SOURCE_DIR}/resources FILES ${NORDCAM_RESOURCES})
target_include_directories(nordcam_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_precompile_headers(nordcam_app PRIVATE <QtWidgets> <AIS_InteractiveContext.hxx> <V3d_View.hxx> <functional> <map> <algorithm>)
target_link_libraries(nordcam_app PUBLIC nordcam_cad Qt6::Widgets Qt6::Svg Qt6::Concurrent Qt6::PrintSupport TKV3d TKOpenGl TKService)
if(UNIX AND NOT APPLE)
  find_package(X11 REQUIRED)
  target_link_libraries(nordcam_app PUBLIC X11::X11 ${CMAKE_DL_LIBS})
endif()

qt_add_executable(nordcam WIN32 main.cpp)
target_link_libraries(nordcam PRIVATE nordcam_app)
if(WIN32) # the icon of the program file
  target_sources(nordcam PRIVATE ${CMAKE_SOURCE_DIR}/resources/logo/nordcam.rc)
endif()
target_compile_definitions(nordcam PRIVATE NORDCAM_VERSION="${PROJECT_VERSION}")

# Norwegian; English is the language in the source.
qt_add_translations(TARGETS nordcam SOURCE_TARGETS nordcam_app
  TS_FILES ${CMAKE_SOURCE_DIR}/i18n/nordcam_nb.ts RESOURCE_PREFIX /i18n)

# Post processors sit next to the program, as plain files that can be edited.
add_custom_command(TARGET nordcam POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/posts $<TARGET_FILE_DIR:nordcam>/posts)
# So are the machine definitions and the jaws. The program writes changes to them, so one that is there is never replaced.
add_custom_command(TARGET nordcam POST_BUILD
  COMMAND ${CMAKE_COMMAND} -DFROM=${CMAKE_SOURCE_DIR}/mdd -DTO=$<TARGET_FILE_DIR:nordcam>/mdd -P ${CMAKE_SOURCE_DIR}/tools/kopier-mdd.cmake
  COMMAND ${CMAKE_COMMAND} -DFROM=${CMAKE_SOURCE_DIR}/jaws -DTO=$<TARGET_FILE_DIR:nordcam>/jaws -DTYPE=ncamjaw -P ${CMAKE_SOURCE_DIR}/tools/kopier-mdd.cmake)
# They are copied when the program is linked, so a change in one of them links it again.
file(GLOB NORDCAM_BESIDE CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/posts/*.lua ${CMAKE_SOURCE_DIR}/mdd/*.mdd ${CMAKE_SOURCE_DIR}/jaws/*.ncamjaw)
set_property(TARGET nordcam APPEND PROPERTY LINK_DEPENDS ${NORDCAM_BESIDE})

if(NOT NORDCAM_NO_TESTS)
  add_executable(nordcam_app_tests ${CMAKE_SOURCE_DIR}/tests/test_app.cpp)
  target_link_libraries(nordcam_app_tests PRIVATE nordcam_app Qt6::Test)
  target_compile_definitions(nordcam_app_tests PRIVATE NORDCAM_QM="$<TARGET_FILE_DIR:nordcam>/nordcam_nb.qm" NORDCAM_MDD="${CMAKE_SOURCE_DIR}/mdd" NORDCAM_JAWS="${CMAKE_SOURCE_DIR}/jaws" NORDCAM_PRIVATE="${CMAKE_SOURCE_DIR}/testdata/privat")
  add_dependencies(nordcam_app_tests nordcam)
  # Plays the simulation and measures it. Built with: cmake --build --preset release --target nordcam_bench
  add_executable(nordcam_bench EXCLUDE_FROM_ALL ${CMAKE_SOURCE_DIR}/tests/bench_playback.cpp)
  target_link_libraries(nordcam_bench PRIVATE nordcam_app Qt6::Test)
  target_compile_definitions(nordcam_bench PRIVATE NORDCAM_MDD="${CMAKE_SOURCE_DIR}/mdd")
  find_program(XVFB_RUN xvfb-run)
  if(XVFB_RUN) # keeps the test off the desktop
    add_test(NAME App COMMAND ${XVFB_RUN} -a -s "-screen 0 1440x900x24" $<TARGET_FILE:nordcam_app_tests>)
  else()
    add_test(NAME App COMMAND nordcam_app_tests)
  endif()
  set_tests_properties(App PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=$<IF:$<BOOL:${UNIX}>,xcb,windows>" TIMEOUT 2700)
endif()
