add_executable(vytrix_engine_tests engine_tests.cpp)
target_link_libraries(vytrix_engine_tests PRIVATE vytrix_engine)
add_test(NAME engine COMMAND vytrix_engine_tests)

add_executable(vytrix_system_policy_tests system_policy_tests.cpp)
target_include_directories(vytrix_system_policy_tests PRIVATE ${CMAKE_SOURCE_DIR}/Core/System)
add_test(NAME system_policy COMMAND vytrix_system_policy_tests)

add_executable(vytrix_network_policy_tests network_policy_tests.cpp)
target_include_directories(vytrix_network_policy_tests PRIVATE ${CMAKE_SOURCE_DIR}/Core/Network)
add_test(NAME network_policy COMMAND vytrix_network_policy_tests)

add_executable(vytrix_memory_clean_policy_tests memory_clean_policy_tests.cpp)
target_include_directories(vytrix_memory_clean_policy_tests PRIVATE ${CMAKE_SOURCE_DIR}/Core)
add_test(NAME memory_clean_policy COMMAND vytrix_memory_clean_policy_tests)



add_executable(vytrix_game_agent_policy_tests game_agent_policy_tests.cpp)
target_include_directories(vytrix_game_agent_policy_tests PRIVATE ${CMAKE_SOURCE_DIR}/Core/Gaming)
add_test(NAME game_agent_policy COMMAND vytrix_game_agent_policy_tests)

add_executable(vytrix_game_library_policy_tests game_library_policy_tests.cpp)
target_include_directories(vytrix_game_library_policy_tests PRIVATE ${CMAKE_SOURCE_DIR}/Core/Gaming)
add_test(NAME game_library_policy COMMAND vytrix_game_library_policy_tests)

find_package(Qt6 6.5 COMPONENTS Core Gui)
if(Qt6_FOUND)
    set(CMAKE_AUTOMOC ON)
    add_executable(vytrix_favorites_persistence_tests favorites_persistence_tests.cpp
        ${CMAKE_SOURCE_DIR}/Core/AppSettings.cpp
        ${CMAKE_SOURCE_DIR}/Core/AppSettings.h
        ${CMAKE_SOURCE_DIR}/Core/Logger.cpp
        ${CMAKE_SOURCE_DIR}/Core/Logger.h)
    target_include_directories(vytrix_favorites_persistence_tests PRIVATE ${CMAKE_SOURCE_DIR}/Core)
    target_link_libraries(vytrix_favorites_persistence_tests PRIVATE Qt6::Core Qt6::Gui)
    add_test(NAME favorites_persistence COMMAND vytrix_favorites_persistence_tests)
endif()

add_executable(vytrix_service_protocol_tests service_protocol_tests.cpp)
target_include_directories(vytrix_service_protocol_tests PRIVATE ${CMAKE_SOURCE_DIR}/Core/System)
add_test(NAME service_protocol COMMAND vytrix_service_protocol_tests)

add_executable(vytrix_service_classifier_tests service_classifier_tests.cpp)
target_include_directories(vytrix_service_classifier_tests PRIVATE ${CMAKE_SOURCE_DIR}/Core/System)
add_test(NAME service_classifier COMMAND vytrix_service_classifier_tests)

add_executable(vytrix_expert_policy_tests expert_policy_tests.cpp)
target_include_directories(vytrix_expert_policy_tests PRIVATE ${CMAKE_SOURCE_DIR})
add_test(NAME expert_policy COMMAND vytrix_expert_policy_tests)

add_executable(vytrix_maintenance_policy_tests maintenance_policy_tests.cpp)
target_include_directories(vytrix_maintenance_policy_tests PRIVATE ${CMAKE_SOURCE_DIR}/Core)
add_test(NAME maintenance_policy COMMAND vytrix_maintenance_policy_tests)

add_executable(vytrix_telemetry_policy_tests telemetry_policy_tests.cpp)
target_include_directories(vytrix_telemetry_policy_tests PRIVATE ${CMAKE_SOURCE_DIR}/Core/Performance)
add_test(NAME telemetry_policy COMMAND vytrix_telemetry_policy_tests)

add_executable(vytrix_net_tests net_tests.cpp
    ${CMAKE_SOURCE_DIR}/Core/Net/DnsPacket.cpp
    ${CMAKE_SOURCE_DIR}/Core/Net/DnsBenchmark.cpp
    ${CMAKE_SOURCE_DIR}/Core/Net/UdpDnsTransport.cpp)
target_include_directories(vytrix_net_tests PRIVATE ${CMAKE_SOURCE_DIR}/Core/Net)
if(WIN32)
    target_link_libraries(vytrix_net_tests PRIVATE ws2_32)
endif()
add_test(NAME net_spec01 COMMAND vytrix_net_tests)

add_executable(vytrix_route_tests route_tests.cpp)
target_include_directories(vytrix_route_tests PRIVATE ${CMAKE_SOURCE_DIR}/Core/Route ${CMAKE_SOURCE_DIR}/Core/Net)
add_test(NAME route_engine COMMAND vytrix_route_tests)

add_executable(vytrix_update_core_tests update_core_tests.cpp
    ${CMAKE_SOURCE_DIR}/Core/Update/ZipPackage.cpp
    ${CMAKE_SOURCE_DIR}/Core/Update/UpdateInstaller.cpp)
target_include_directories(vytrix_update_core_tests PRIVATE ${CMAKE_SOURCE_DIR}/Core)
target_link_libraries(vytrix_update_core_tests PRIVATE vytrix_miniz)
add_test(NAME update_core COMMAND vytrix_update_core_tests)

# Integração do UpdateManager contra um servidor HTTP local (Linux/macOS; precisa de python3).
if(NOT WIN32)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        set(CMAKE_AUTOMOC ON)
        add_executable(vytrix_update_manager_tests update_manager_tests.cpp
            ${CMAKE_SOURCE_DIR}/Core/Update/UpdateManager.cpp
            ${CMAKE_SOURCE_DIR}/Core/Update/UpdateManager.h
            ${CMAKE_SOURCE_DIR}/Core/Update/UpdateRelease.cpp
            ${CMAKE_SOURCE_DIR}/Core/Update/ZipPackage.cpp
            ${CMAKE_SOURCE_DIR}/Core/Update/UpdateInstaller.cpp)
        target_include_directories(vytrix_update_manager_tests PRIVATE ${CMAKE_SOURCE_DIR}/Core ${CMAKE_SOURCE_DIR}/Core/Update)
        target_compile_definitions(vytrix_update_manager_tests PRIVATE VYTRIX_UPDATE_TESTING)
        target_link_libraries(vytrix_update_manager_tests PRIVATE Qt6::Core Qt6::Network Qt6::Concurrent vytrix_miniz)
        add_test(NAME update_manager COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/run_update_manager_tests.py $<TARGET_FILE:vytrix_update_manager_tests>)
    endif()
endif()
