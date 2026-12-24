cmake_minimum_required(VERSION 3.21)
# A versão do VYTRIX vive SÓ aqui: alimenta o .exe, o ficheiro .rc, o instalador, o atualizador e as releases.
project(VYTRIX VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/utf-8 /permissive- /W3)
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick Widgets Network Concurrent Sql)
qt_standard_project_setup(REQUIRES 6.5)

# Biblioteca zip (miniz, domínio público): usada pela app e pelo VYTRIXUpdater para validar pacotes.
add_library(vytrix_miniz STATIC ThirdParty/miniz/miniz.c)
target_include_directories(vytrix_miniz PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/miniz)
set_target_properties(vytrix_miniz PROPERTIES C_STANDARD 11 POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(vytrix_miniz PRIVATE /W0)
else()
    target_compile_options(vytrix_miniz PRIVATE -w)
endif()

# Informação de versão do .exe gerada a partir da versão do projeto.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(App/VYTRIX.rc.in "${CMAKE_CURRENT_BINARY_DIR}/generated/VYTRIX.rc" @ONLY)

add_subdirectory(Core)
add_subdirectory(Service)
add_subdirectory(Updater)

option(VYTRIX_BUILD_TESTS "Compilar os testes do motor" OFF)
if(VYTRIX_BUILD_TESTS)
    enable_testing()
    add_subdirectory(Tests)
endif()

include(UI/QmlFiles.cmake)

# Executável (o ícone entra pelo ficheiro .rc)
qt_add_executable(VYTRIX WIN32
    App/main.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/generated/VYTRIX.rc
)

# Tema singleton (tem de ser declarado ANTES do qt_add_qml_module)
set_source_files_properties(UI/Themes/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# Módulo QML embutido no próprio .exe (sem plugins externos)
qt_add_qml_module(VYTRIX
    URI Vytrix.UI
    VERSION 1.0
    QML_FILES ${VYTRIX_QML_FILES}
)

# Imagens usadas dentro do .exe (ícone da janela, bandeja e animação de abertura)
qt_add_resources(VYTRIX "vytrix_assets"
    PREFIX "/"
    FILES
        Assets/Images/vytrix.png
        Assets/Icons/vytrix-tray.png
        Catalog/tweaks.json
        Catalog/anti_cheats.json
        Catalog/dns_providers.json
)

target_link_libraries(VYTRIX PRIVATE
    Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Widgets Qt6::Network Qt6::Concurrent Qt6::Sql
    vytrix_core
)

target_compile_definitions(VYTRIX PRIVATE VYTRIX_VERSION="${PROJECT_VERSION}")
