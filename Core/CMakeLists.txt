add_subdirectory(Engine)

add_library(vytrix_core STATIC
    Logger.cpp
    AppSettings.cpp
    NotificationCenter.cpp
    Optimization.cpp
    OptimizationModel.cpp
    VytrixCore.cpp
    Update/UpdateManager.cpp
    Update/UpdateManager.h
    Update/UpdateRelease.cpp
    Update/UpdateRelease.h
    Update/UpdateInstaller.cpp
    Update/UpdateInstaller.h
    Update/ZipPackage.cpp
    Update/ZipPackage.h
    Update/UpdatePolicy.h
    Update/SemVer.h
    Update/Sha256.h
    System/WindowEffects.cpp
    System/TrayController.cpp
    System/SingleInstance.cpp
    System/Elevation.cpp
    System/ServiceClient.cpp
    System/ServiceClient.h
    System/Service/ServiceProtocol.h
    System/Service/ServicePolicy.h
    System/Service/ServiceClassifier.h
    System/Service/ServiceLedger.h
    System/Service/ServiceInspector.h
    System/Service/ServiceInspector.cpp
    System/ServiceOptimizer.cpp
    System/ServiceOptimizer.h
    System/Service/WatchdogPolicy.h
    System/SystemOperations.cpp
    System/SystemOperations.h
    System/SystemPolicy.h
    Tweaks/WinRegistry.cpp
    Tweaks/NvDrsRegistry.cpp
    Tweaks/HardwareProbe.cpp
    Tweaks/JsonStateStore.cpp
    Tweaks/CatalogLoader.cpp
    Tweaks/TweakModel.cpp
    Net/DnsPacket.cpp
    Net/DnsBenchmark.cpp
    Net/UdpDnsTransport.cpp
    Net/NetProbe.cpp
    Route/RouteSystem.cpp
    Route/RouteSystem.h
    Route/RouteEngine.cpp
    Route/RouteEngine.h
    Net/DnsLab.cpp
    Net/DnsLab.h
    Net/ConnectionsManager.cpp
    Net/ConnectionsManager.h
    Memory/MemoryManager.cpp
    Memory/MemoryManager.h
    Memory/MemoryCleanPolicy.h
    Network/NetworkManager.cpp
    Network/NetworkManager.h
    Gaming/GameAgentManager.cpp
    Gaming/GameAgentManager.h
    Gaming/GameAgentPolicy.h
    Gaming/GameLibraryPolicy.h
    Performance/TelemetryManager.cpp
    Performance/TelemetryManager.h
    Performance/TelemetryPolicy.h
    Network/NetworkPolicy.h
    Network/GameTrafficPolicy.h
    Maintenance/MaintenancePolicy.h
    Maintenance/SystemCleanerManager.cpp
    Maintenance/SystemCleanerManager.h
    Maintenance/StartupManager.cpp
    Maintenance/StartupManager.h
    Maintenance/MaintenanceManager.cpp
    Maintenance/MaintenanceManager.h
)

target_include_directories(vytrix_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/Tweaks ${CMAKE_CURRENT_SOURCE_DIR}/Network ${CMAKE_CURRENT_SOURCE_DIR}/Net ${CMAKE_CURRENT_SOURCE_DIR}/Route ${CMAKE_BINARY_DIR}/generated)

target_link_libraries(vytrix_core PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::Concurrent Qt6::Sql vytrix_engine vytrix_miniz)

if(WIN32)
    target_compile_definitions(vytrix_core PRIVATE UNICODE _UNICODE WINVER=0x0A00 _WIN32_WINNT=0x0A00)
    target_link_libraries(vytrix_core PRIVATE dwmapi advapi32 shell32 PowrProf Taskschd ole32 oleaut32 iphlpapi ws2_32 wbemuuid pdh wevtapi psapi wtsapi32 srclient setupapi wintrust crypt32 netapi32)

    # Perfil global do driver NVIDIA (SDK oficial, MIT) — só em 64 bits
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(VYTRIX_NVAPI_DIR ${CMAKE_SOURCE_DIR}/ThirdParty/nvapi)
        set(VYTRIX_NVAPI_LIB ${VYTRIX_NVAPI_DIR}/amd64/nvapi64.lib)
        if(EXISTS "${VYTRIX_NVAPI_LIB}")
            target_compile_definitions(vytrix_core PRIVATE VYTRIX_HAS_NVAPI)
            target_include_directories(vytrix_core PRIVATE ${VYTRIX_NVAPI_DIR})
            target_link_libraries(vytrix_core PRIVATE ${VYTRIX_NVAPI_LIB})
        else()
            message(WARNING "NVAPI SDK library nvapi64.lib not found. NVIDIA DRS tweaks will be reported as unavailable; the application remains buildable.")
        endif()
    endif()
endif()
