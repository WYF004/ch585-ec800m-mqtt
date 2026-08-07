cmake_minimum_required(VERSION 3.16)
project(ch585_ec800m_mqtt C)

add_library(ec800m_mqtt STATIC
    src/ec800m_mqtt.c
    src/ec800m_mqtt_parser.c
)

target_include_directories(ec800m_mqtt
    PUBLIC include
    PRIVATE src
)

target_compile_features(ec800m_mqtt PUBLIC c_std_99)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(ec800m_mqtt PRIVATE
        -Wall -Wextra -Wpedantic -Wconversion -Wshadow
    )
endif()

option(EC800M_MQTT_BUILD_TESTS "Build parser tests" ON)
if(EC800M_MQTT_BUILD_TESTS)
    enable_testing()
    add_executable(ec800m_mqtt_parser_test tests/test_parser.c)
    target_link_libraries(ec800m_mqtt_parser_test PRIVATE ec800m_mqtt)
    target_include_directories(ec800m_mqtt_parser_test PRIVATE src)
    add_test(NAME parser COMMAND ec800m_mqtt_parser_test)
endif()
