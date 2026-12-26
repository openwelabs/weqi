if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.16)
    project(WeqiTests LANGUAGES CXX)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets Network Test)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# 引擎与控制器公共源文件
set(WEQI_ENGINE_SOURCES
    ../src/GameState.cpp
    ../src/GameState.h
    ../src/ChessRules.cpp
    ../src/ChessRules.h
    ../src/Move.h
    ../src/MoveHistory.cpp
    ../src/MoveHistory.h
    ../src/GameController.cpp
    ../src/GameController.h
    ../src/ChessPiece.cpp
    ../src/ChessPiece.h
    ../src/data/AIProviderManager.cpp
    ../src/data/AIProviderManager.h
    ../src/data/DataPaths.cpp
    ../src/data/DataPaths.h
    ../src/ai/AIManager.cpp
    ../src/ai/AIManager.h
)

set(WEQI_TEST_INCLUDES
    ../src
    ../src/data
    ../src/ai
    ../src/ui
    ../src/pages
    ../src/net
)

qt_add_executable(test_movement
    test_movement.cpp
    ${WEQI_ENGINE_SOURCES}
)
target_include_directories(test_movement PRIVATE ${WEQI_TEST_INCLUDES})
target_link_libraries(test_movement PRIVATE Qt6::Widgets Qt6::Test)

# 国际化测试：验证语言列表/显示、手动选择、持久化、跟随系统、
# 对局中途切换语言不丢状态、AI 模型名称不被翻译。
qt_add_executable(test_i18n
    test_i18n.cpp
    ${WEQI_ENGINE_SOURCES}
    ../src/data/SettingsManager.cpp
    ../src/data/SettingsManager.h
    ../src/data/LanguageManager.cpp
    ../src/data/LanguageManager.h
)
target_include_directories(test_i18n PRIVATE ${WEQI_TEST_INCLUDES})
target_link_libraries(test_i18n PRIVATE Qt6::Widgets Qt6::Test)

# AI 自动化测试所需的走法验证器（供 tools/ai_autotest.py 调用）
qt_add_executable(ai_move_validator
    ../tools/ai_move_validator.cpp
    ${WEQI_ENGINE_SOURCES}
)
target_include_directories(ai_move_validator PRIVATE ${WEQI_TEST_INCLUDES})
target_link_libraries(ai_move_validator PRIVATE Qt6::Widgets)

# AIManager 异步通信测试（本地假脚本，不联网）
qt_add_executable(test_ai_manager
    test_ai_manager.cpp
    ${WEQI_ENGINE_SOURCES}
)
target_include_directories(test_ai_manager PRIVATE ${WEQI_TEST_INCLUDES})
target_link_libraries(test_ai_manager PRIVATE Qt6::Widgets Qt6::Network Qt6::Test)

# UI 回归测试：复用主程序源码，验证 AI 思考面板显隐与进度文本
qt_add_executable(test_ui_thinking
    test_ui_thinking.cpp
    ${WEQI_APP_SOURCES}
)
target_include_directories(test_ui_thinking PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/data
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/ui
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/pages
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/ai
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/net
)
target_link_libraries(test_ui_thinking PRIVATE Qt6::Widgets Qt6::Network Qt6::Test)

# Windows 下 Qt 测试默认是 GUI 子系统程序，ctest 捕获不到输出；改为控制台程序便于 CI
if(WIN32)
    foreach(_t test_movement test_i18n test_ai_manager test_ui_thinking)
        if(TARGET ${_t})
            set_target_properties(${_t} PROPERTIES WIN32_EXECUTABLE FALSE)
        endif()
    endforeach()
endif()

enable_testing()
add_test(NAME movement COMMAND test_movement)
add_test(NAME i18n COMMAND test_i18n)
add_test(NAME ai_manager COMMAND test_ai_manager)
add_test(NAME ui_thinking COMMAND test_ui_thinking)

# Python AI 适配器单元测试
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    set(AI_ADAPTER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../ai_adapter")
    add_test(NAME ai_parser
        COMMAND "${Python3_EXECUTABLE}" "${AI_ADAPTER_DIR}/test_parser.py"
        WORKING_DIRECTORY "${AI_ADAPTER_DIR}")
    add_test(NAME ai_i18n
        COMMAND "${Python3_EXECUTABLE}" "${AI_ADAPTER_DIR}/test_i18n_ai.py"
        WORKING_DIRECTORY "${AI_ADAPTER_DIR}")
endif()
