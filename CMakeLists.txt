cmake_minimum_required(VERSION 3.20)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" PRIVATE_PINYIN_VERSION)
string(STRIP "${PRIVATE_PINYIN_VERSION}" PRIVATE_PINYIN_VERSION)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
project(private_pinyin VERSION ${PRIVATE_PINYIN_VERSION} LANGUAGES CXX)
if(NOT WIN32)
  message(FATAL_ERROR "This prototype currently targets Windows.")
endif()

add_library(pinyin_core src/unified_dictionary.cpp src/lexicon.cpp src/context_ranking.cpp src/sentence_decoder.cpp src/user_store.cpp src/input_session.cpp src/learning_dictionary.cpp src/user_data.cpp src/punctuation.cpp src/ime_settings.cpp src/english_input.cpp src/dictionary_manager.cpp src/input_statistics.cpp src/vocabulary_growth.cpp)
target_include_directories(pinyin_core PUBLIC include)
target_link_libraries(pinyin_core PRIVATE winsqlite3 advapi32)
target_compile_features(pinyin_core PUBLIC cxx_std_17)
if(MSVC)
  target_compile_options(pinyin_core PUBLIC /utf-8 PRIVATE /W4 /permissive-)
else()
  target_compile_options(pinyin_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(private_pinyin src/main.cpp src/dictionary_cli.cpp)
target_link_libraries(private_pinyin PRIVATE pinyin_core)
add_library(pinyin_sync src/dictionary_sync.cpp src/sync_http.cpp src/sync_settings.cpp)
target_compile_definitions(pinyin_sync PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00)
target_link_libraries(pinyin_sync PUBLIC pinyin_core PRIVATE winhttp crypt32 advapi32)
if(MSVC)
  target_compile_options(pinyin_sync PRIVATE /W4 /permissive-)
endif()
add_custom_command(TARGET private_pinyin POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:private_pinyin>/data"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/data/base.tsv"
    "$<TARGET_FILE_DIR:private_pinyin>/data/base.tsv"
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:private_pinyin>/docs"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/docs/agent-dictionaries.md"
    "$<TARGET_FILE_DIR:private_pinyin>/docs/agent-dictionaries.md"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/docs/personal-dictionaries.md"
    "$<TARGET_FILE_DIR:private_pinyin>/docs/personal-dictionaries.md"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/docs/local-dictionary-sync.md"
    "$<TARGET_FILE_DIR:private_pinyin>/docs/local-dictionary-sync.md"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/docs/user-data.md"
    "$<TARGET_FILE_DIR:private_pinyin>/docs/user-data.md"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/docs/input-statistics.md"
    "$<TARGET_FILE_DIR:private_pinyin>/docs/input-statistics.md"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/docs/cloud-sync.md"
    "$<TARGET_FILE_DIR:private_pinyin>/docs/cloud-sync.md"
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:private_pinyin>/tools"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/sync_server.py"
    "$<TARGET_FILE_DIR:private_pinyin>/tools/sync_server.py")

function(copy_dictionary_notices target)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${target}>/data/licenses"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
      "$<TARGET_FILE_DIR:${target}>/THIRD_PARTY_NOTICES.md"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/data/licenses/jieba-MIT.txt"
      "$<TARGET_FILE_DIR:${target}>/data/licenses/jieba-MIT.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/data/licenses/phrases-MIT.txt"
      "$<TARGET_FILE_DIR:${target}>/data/licenses/phrases-MIT.txt")
endfunction()
copy_dictionary_notices(private_pinyin)

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  enable_language(RC)
  configure_file(src/ime/private_pinyin_ime.rc.in generated/private_pinyin_ime.rc @ONLY)
  add_library(private_pinyin_ime SHARED
    src/ime/module.cpp src/ime/text_service.cpp src/ime/candidate_window.cpp
    src/ime/display_attribute.cpp src/ime/language_bar.cpp src/ime/icon_rotation.cpp src/ime/private_pinyin_ime.def
    "${CMAKE_CURRENT_BINARY_DIR}/generated/private_pinyin_ime.rc")
  target_include_directories(private_pinyin_ime PRIVATE src/ime)
  target_compile_definitions(private_pinyin_ime PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00 WINVER=0x0A00)
  target_link_libraries(private_pinyin_ime PRIVATE pinyin_core ole32 oleaut32 uuid user32 gdi32 advapi32 shell32 comctl32)
  if(MSVC)
    target_compile_options(private_pinyin_ime PRIVATE /W4 /permissive-)
  endif()
  add_custom_command(TARGET private_pinyin_ime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:private_pinyin_ime>/data"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/data/base.tsv"
      "$<TARGET_FILE_DIR:private_pinyin_ime>/data/base.tsv"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/ico"
      "$<TARGET_FILE_DIR:private_pinyin_ime>/ico")
  add_executable(private_pinyin_demo WIN32 src/ime_demo.cpp)
  copy_dictionary_notices(private_pinyin_ime)
  target_include_directories(private_pinyin_demo PRIVATE src/ime tests)
  target_compile_definitions(private_pinyin_demo PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00)
  target_link_libraries(private_pinyin_demo PRIVATE pinyin_core ole32 oleaut32 uuid user32 gdi32)
  add_dependencies(private_pinyin_demo private_pinyin_ime)
  add_executable(private_pinyin_settings WIN32 src/settings_main.cpp src/settings_growth_chart.cpp src/settings.rc src/settings.manifest)
  add_executable(private_pinyin_sync WIN32 src/sync_main.cpp)
  target_compile_definitions(private_pinyin_sync PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00)
  target_link_libraries(private_pinyin_sync PRIVATE pinyin_sync shell32)
  add_dependencies(private_pinyin_settings private_pinyin_sync)
  target_compile_definitions(private_pinyin_settings PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00
    PRIVATE_PINYIN_VERSION="${PROJECT_VERSION}")
  target_link_libraries(private_pinyin_settings PRIVATE pinyin_sync user32 gdi32 shell32 comdlg32 comctl32 uxtheme)
  if(MSVC)
    target_compile_options(private_pinyin_settings PRIVATE /W4 /permissive-)
  endif()
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(dictionary_sync_tests tests/dictionary_sync_tests.cpp)
  target_link_libraries(dictionary_sync_tests PRIVATE pinyin_sync)
  add_test(NAME dictionary_sync COMMAND dictionary_sync_tests)
  if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    add_executable(sync_http_tests tests/sync_http_tests.cpp)
    target_link_libraries(sync_http_tests PRIVATE pinyin_sync)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
      add_test(NAME dictionary_sync_http COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/sync_integration_tests.py"
        "$<TARGET_FILE:sync_http_tests>" "$<TARGET_FILE:private_pinyin_sync>"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/sync_server.py")
      set_tests_properties(dictionary_sync_http PROPERTIES TIMEOUT 120)
    endif()
  endif()
  add_executable(vocabulary_growth_tests tests/vocabulary_growth_tests.cpp)
  target_link_libraries(vocabulary_growth_tests PRIVATE pinyin_core)
  add_test(NAME vocabulary_growth COMMAND vocabulary_growth_tests)
  add_executable(input_statistics_tests tests/input_statistics_tests.cpp)
  target_link_libraries(input_statistics_tests PRIVATE pinyin_core)
  add_test(NAME input_statistics COMMAND input_statistics_tests)
  add_executable(user_data_tests tests/user_data_tests.cpp)
  target_link_libraries(user_data_tests PRIVATE pinyin_core)
  add_test(NAME shared_user_data COMMAND user_data_tests)
  add_executable(personal_dictionary_tests tests/personal_dictionary_tests.cpp)
  add_executable(main_dictionary_tests tests/main_dictionary_tests.cpp)
  target_link_libraries(main_dictionary_tests PRIVATE pinyin_core)
  add_test(NAME main_dictionary COMMAND main_dictionary_tests)
  target_link_libraries(personal_dictionary_tests PRIVATE pinyin_core)
  add_test(NAME personal_dictionary COMMAND personal_dictionary_tests)
  add_executable(dictionary_manager_tests tests/dictionary_manager_tests.cpp)
  target_link_libraries(dictionary_manager_tests PRIVATE pinyin_core)
  add_test(NAME dictionary_manager COMMAND dictionary_manager_tests)
  add_executable(english_input_tests tests/english_input_tests.cpp)
  target_link_libraries(english_input_tests PRIVATE pinyin_core)
  add_test(NAME english_input COMMAND english_input_tests "${CMAKE_CURRENT_SOURCE_DIR}/data/base.tsv")
  add_executable(completion_tests tests/completion_tests.cpp)
  target_link_libraries(completion_tests PRIVATE pinyin_core)
  add_test(NAME pinyin_completion COMMAND completion_tests "${CMAKE_CURRENT_SOURCE_DIR}/data/base.tsv")
  add_executable(settings_tests tests/settings_tests.cpp)
  target_link_libraries(settings_tests PRIVATE pinyin_core)
  add_test(NAME ime_settings COMMAND settings_tests)
  add_executable(punctuation_tests tests/punctuation_tests.cpp)
  target_link_libraries(punctuation_tests PRIVATE pinyin_core)
  add_test(NAME pinyin_punctuation COMMAND punctuation_tests "${CMAKE_CURRENT_SOURCE_DIR}/data/base.tsv")
  add_executable(abbreviation_tests tests/abbreviation_tests.cpp)
  target_link_libraries(abbreviation_tests PRIVATE pinyin_core)
  add_test(NAME pinyin_abbreviations COMMAND abbreviation_tests "${CMAKE_CURRENT_SOURCE_DIR}/data/base.tsv")
  add_executable(sentence_tests tests/sentence_tests.cpp)
  target_link_libraries(sentence_tests PRIVATE pinyin_core)
  add_test(NAME sentence_decoder COMMAND sentence_tests "${CMAKE_CURRENT_SOURCE_DIR}/data/base.tsv")
  add_executable(learning_tests tests/learning_tests.cpp)
  target_link_libraries(learning_tests PRIVATE pinyin_core)
  add_test(NAME local_learning COMMAND learning_tests)
  add_executable(word_feedback_tests tests/word_feedback_tests.cpp)
  target_link_libraries(word_feedback_tests PRIVATE pinyin_core)
  add_test(NAME word_feedback COMMAND word_feedback_tests "${CMAKE_CURRENT_SOURCE_DIR}/data/base.tsv")
  add_executable(context_ranking_tests tests/context_ranking_tests.cpp)
  target_link_libraries(context_ranking_tests PRIVATE pinyin_core)
  add_test(NAME context_ranking COMMAND context_ranking_tests "${CMAKE_CURRENT_SOURCE_DIR}/data/base.tsv")
  add_executable(dictionary_tests tests/dictionary_tests.cpp)
  target_link_libraries(dictionary_tests PRIVATE pinyin_core)
  add_test(NAME pinyin_dictionary COMMAND dictionary_tests "${CMAKE_CURRENT_SOURCE_DIR}/data/base.tsv"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/tgh-2013-levels-1-2.txt")
  add_executable(pinyin_tests tests/core_tests.cpp)
  target_link_libraries(pinyin_tests PRIVATE pinyin_core)
  add_test(NAME pinyin_core COMMAND pinyin_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/base-demo.tsv")
  add_executable(input_session_tests tests/input_session_tests.cpp)
  target_link_libraries(input_session_tests PRIVATE pinyin_core)
  add_test(NAME input_session COMMAND input_session_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/base-demo.tsv")
  if(TARGET private_pinyin_ime)
    add_executable(growth_chart_tests tests/growth_chart_tests.cpp src/settings_growth_chart.cpp)
    target_include_directories(growth_chart_tests PRIVATE src)
    target_link_libraries(growth_chart_tests PRIVATE pinyin_core user32 gdi32)
    add_test(NAME vocabulary_growth_chart COMMAND growth_chart_tests "${CMAKE_CURRENT_BINARY_DIR}/diagnostics/growth-chart")
    add_executable(statistics_tsf_tests tests/statistics_tsf_tests.cpp)
    target_include_directories(statistics_tsf_tests PRIVATE src/ime tests)
    target_link_libraries(statistics_tsf_tests PRIVATE pinyin_core ole32 oleaut32 uuid user32)
    add_dependencies(statistics_tsf_tests private_pinyin_ime)
    add_test(NAME tsf_statistics COMMAND statistics_tsf_tests "$<TARGET_FILE:private_pinyin_ime>")
    add_executable(dictionary_tsf_tests tests/dictionary_tsf_tests.cpp)
    target_include_directories(dictionary_tsf_tests PRIVATE src/ime tests)
    target_link_libraries(dictionary_tsf_tests PRIVATE pinyin_core ole32 oleaut32 uuid user32)
    add_dependencies(dictionary_tsf_tests private_pinyin_ime)
    add_test(NAME tsf_dictionaries COMMAND dictionary_tsf_tests "$<TARGET_FILE:private_pinyin_ime>")
    add_executable(english_tsf_tests tests/english_tsf_tests.cpp)
    target_include_directories(english_tsf_tests PRIVATE src/ime tests)
    target_link_libraries(english_tsf_tests PRIVATE pinyin_core ole32 oleaut32 uuid user32)
    add_dependencies(english_tsf_tests private_pinyin_ime)
    add_test(NAME tsf_english COMMAND english_tsf_tests "$<TARGET_FILE:private_pinyin_ime>")
    add_executable(completion_tsf_tests tests/completion_tsf_tests.cpp)
    target_include_directories(completion_tsf_tests PRIVATE src/ime tests)
    target_link_libraries(completion_tsf_tests PRIVATE pinyin_core ole32 oleaut32 uuid user32)
    add_dependencies(completion_tsf_tests private_pinyin_ime)
    add_test(NAME tsf_completion COMMAND completion_tsf_tests "$<TARGET_FILE:private_pinyin_ime>")
    add_executable(language_bar_tests tests/language_bar_tests.cpp src/ime/language_bar.cpp src/ime/icon_rotation.cpp)
    target_include_directories(language_bar_tests PRIVATE src/ime)
    target_compile_definitions(language_bar_tests PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00)
    target_link_libraries(language_bar_tests PRIVATE pinyin_core ole32 oleaut32 uuid user32 gdi32)
    add_test(NAME language_bar COMMAND language_bar_tests)
    add_executable(icon_rotation_tests tests/icon_rotation_tests.cpp src/ime/icon_rotation.cpp)
    target_include_directories(icon_rotation_tests PRIVATE src/ime tests)
    target_link_libraries(icon_rotation_tests PRIVATE pinyin_core user32 gdi32)
    add_test(NAME icon_rotation COMMAND icon_rotation_tests "${CMAKE_CURRENT_SOURCE_DIR}/ico")
    add_executable(settings_tsf_tests tests/settings_tsf_tests.cpp)
    target_include_directories(settings_tsf_tests PRIVATE src/ime tests)
    target_link_libraries(settings_tsf_tests PRIVATE pinyin_core ole32 oleaut32 uuid user32)
    add_dependencies(settings_tsf_tests private_pinyin_ime)
    add_test(NAME tsf_settings COMMAND settings_tsf_tests "$<TARGET_FILE:private_pinyin_ime>")
    add_executable(candidate_window_tests tests/candidate_window_tests.cpp src/ime/candidate_window.cpp)
    target_include_directories(candidate_window_tests PRIVATE src/ime)
    target_compile_definitions(candidate_window_tests PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00)
    target_link_libraries(candidate_window_tests PRIVATE pinyin_core ole32 oleaut32 uuid user32 gdi32)
    add_test(NAME candidate_window COMMAND candidate_window_tests)
    add_executable(tsf_com_tests tests/tsf_com_tests.cpp)
    target_include_directories(tsf_com_tests PRIVATE src/ime)
    target_link_libraries(tsf_com_tests PRIVATE pinyin_core ole32 oleaut32 uuid)
    add_dependencies(tsf_com_tests private_pinyin_ime)
    add_test(NAME tsf_com COMMAND tsf_com_tests "$<TARGET_FILE:private_pinyin_ime>")
    add_executable(tsf_integration_tests tests/tsf_integration_tests.cpp)
    target_include_directories(tsf_integration_tests PRIVATE src/ime tests)
    target_link_libraries(tsf_integration_tests PRIVATE pinyin_core ole32 oleaut32 uuid user32)
    add_dependencies(tsf_integration_tests private_pinyin_ime)
    add_test(NAME tsf_integration COMMAND tsf_integration_tests "$<TARGET_FILE:private_pinyin_ime>")
    add_executable(layout_tsf_tests tests/layout_tsf_tests.cpp)
    target_include_directories(layout_tsf_tests PRIVATE src/ime tests)
    target_link_libraries(layout_tsf_tests PRIVATE pinyin_core ole32 oleaut32 uuid user32 imm32)
    add_dependencies(layout_tsf_tests private_pinyin_ime)
    add_test(NAME tsf_layout COMMAND layout_tsf_tests "$<TARGET_FILE:private_pinyin_ime>")
    add_executable(reentrant_tsf_tests tests/reentrant_tsf_tests.cpp)
    target_include_directories(reentrant_tsf_tests PRIVATE src/ime tests)
    target_link_libraries(reentrant_tsf_tests PRIVATE pinyin_core ole32 oleaut32 uuid user32)
    add_dependencies(reentrant_tsf_tests private_pinyin_ime)
    add_test(NAME tsf_reentrancy COMMAND reentrant_tsf_tests "$<TARGET_FILE:private_pinyin_ime>")
    if(MSVC)
      add_executable(host_runtime_tsf_tests tests/host_runtime_tsf_tests.cpp)
      target_include_directories(host_runtime_tsf_tests PRIVATE src/ime tests)
      target_compile_features(host_runtime_tsf_tests PRIVATE cxx_std_17)
      target_compile_options(host_runtime_tsf_tests PRIVATE /utf-8 /W4 /permissive-)
      set_property(TARGET host_runtime_tsf_tests PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
      target_link_libraries(host_runtime_tsf_tests PRIVATE ole32 oleaut32 uuid user32)
      add_dependencies(host_runtime_tsf_tests private_pinyin_ime)
      add_test(NAME tsf_host_runtime COMMAND host_runtime_tsf_tests "$<TARGET_FILE:private_pinyin_ime>")
    endif()
    add_executable(punctuation_tsf_tests tests/punctuation_tsf_tests.cpp)
    target_include_directories(punctuation_tsf_tests PRIVATE src/ime tests)
    target_link_libraries(punctuation_tsf_tests PRIVATE pinyin_core ole32 oleaut32 uuid user32)
    add_dependencies(punctuation_tsf_tests private_pinyin_ime)
    add_test(NAME tsf_punctuation COMMAND punctuation_tsf_tests "$<TARGET_FILE:private_pinyin_ime>")
  endif()
  find_program(PWSH_EXECUTABLE NAMES pwsh)
  if(PWSH_EXECUTABLE)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
      add_test(NAME sync_settings_ui COMMAND "${PWSH_EXECUTABLE}" -NoProfile -File
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/sync_settings_ui_tests.ps1"
        -Executable "$<TARGET_FILE:private_pinyin_settings>" -Screenshot "${CMAKE_CURRENT_BINARY_DIR}/sync-settings-preview.png")
      set_tests_properties(sync_settings_ui PROPERTIES TIMEOUT 45)
      add_test(NAME unified_dictionary_ui COMMAND "${PWSH_EXECUTABLE}" -NoProfile -File
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/main_merge_ui_tests.ps1"
        -Executable "$<TARGET_FILE:private_pinyin_settings>" -Screenshot "${CMAKE_CURRENT_BINARY_DIR}/main-merge-preview.png")
      set_tests_properties(unified_dictionary_ui PROPERTIES TIMEOUT 60)
    endif()
    add_test(NAME unified_cli COMMAND "${PWSH_EXECUTABLE}" -NoProfile -File
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/personal_cli_tests.ps1" -Executable "$<TARGET_FILE:private_pinyin>")
    add_test(NAME dictionary_cli COMMAND "${PWSH_EXECUTABLE}" -NoProfile -File
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/dictionary_cli_tests.ps1" -Executable "$<TARGET_FILE:private_pinyin>")
    add_test(NAME pinyin_cli COMMAND "${PWSH_EXECUTABLE}" -NoProfile -File
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_tests.ps1"
      -Executable "$<TARGET_FILE:private_pinyin>")
  endif()
endif()
