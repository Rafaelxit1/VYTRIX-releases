if(WIN32)
    add_library(vytrix_service_engine STATIC ServiceEngine.cpp ServiceEngine.h
    ${CMAKE_SOURCE_DIR}/Core/System/Service/ServiceInspector.cpp
    ${CMAKE_SOURCE_DIR}/Core/System/Service/ServiceInspector.h
    ${CMAKE_SOURCE_DIR}/Core/System/Service/ServiceClassifier.h
    ${CMAKE_SOURCE_DIR}/Core/System/Service/ServiceLedger.h)
    target_include_directories(vytrix_service_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/Core/System)
    target_link_libraries(vytrix_service_engine PUBLIC advapi32 taskschd ole32 oleaut32 srclient shell32 setupapi netapi32)
    target_compile_definitions(vytrix_service_engine PUBLIC UNICODE _UNICODE WINVER=0x0A00 _WIN32_WINNT=0x0A00)

    add_executable(VytrixService VytrixService.cpp)
    target_link_libraries(VytrixService PRIVATE vytrix_service_engine advapi32 wtsapi32 shell32)
    target_compile_definitions(VytrixService PRIVATE UNICODE _UNICODE WINVER=0x0A00 _WIN32_WINNT=0x0A00)

    add_executable(VytrixRecovery VytrixRecovery.cpp)
    target_link_libraries(VytrixRecovery PRIVATE vytrix_service_engine advapi32)
    target_compile_definitions(VytrixRecovery PRIVATE UNICODE _UNICODE WINVER=0x0A00 _WIN32_WINNT=0x0A00)
endif()
