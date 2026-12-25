# VYTRIXUpdater.exe — auxiliar sem janela que instala atualizações (só Windows).
if(WIN32)
    add_executable(VYTRIXUpdater WIN32
        VYTRIXUpdater.cpp
        ${CMAKE_SOURCE_DIR}/Core/Update/ZipPackage.cpp
        ${CMAKE_SOURCE_DIR}/Core/Update/UpdateInstaller.cpp
        ${CMAKE_SOURCE_DIR}/Core/Update/ZipPackage.h
        ${CMAKE_SOURCE_DIR}/Core/Update/UpdateInstaller.h
        ${CMAKE_SOURCE_DIR}/Core/Update/Sha256.h
        ${CMAKE_SOURCE_DIR}/Core/Update/SemVer.h)
    target_include_directories(VYTRIXUpdater PRIVATE ${CMAKE_SOURCE_DIR}/Core)
    target_link_libraries(VYTRIXUpdater PRIVATE vytrix_miniz advapi32 shell32)
    target_compile_definitions(VYTRIXUpdater PRIVATE UNICODE _UNICODE WINVER=0x0A00 _WIN32_WINNT=0x0A00)
    if(MSVC)
        target_compile_options(VYTRIXUpdater PRIVATE /utf-8 /W3)
        target_link_options(VYTRIXUpdater PRIVATE /MANIFESTUAC:NO)
    endif()
endif()
