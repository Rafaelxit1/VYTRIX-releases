@echo off
setlocal EnableExtensions EnableDelayedExpansion
cd /d "%~dp0"
title VYTRIX - Build

rem ============================================================
rem  VYTRIX - build automatico (Windows 10/11, MSVC + Qt 6)
rem  Verifica tudo o que e preciso e INSTALA AUTOMATICAMENTE o que faltar:
rem    CMake, Visual Studio 2022 Build Tools (MSVC), Python (so para o Qt) e Qt 6.
rem  Uso:  build.bat          compila e organiza o Dist\VYTRIX
rem        build.bat run      compila e abre o VYTRIX
rem        build.bat clean    apaga a pasta Build e recompila
rem ============================================================

set "QT_VERSION=6.8.1"
set "QT_ARCH=win64_msvc2022_64"
set "QT_FOLDER=msvc2022_64"
set "QT_INSTALL_ROOT=C:\Qt"
set "CONFIG=Release"
set "BUILD_DIR=%~dp0Build"
set "DIST_DIR=%~dp0Dist\VYTRIX"
set "PF86=%ProgramFiles(x86)%"
set "VS_RETRIED=0"
set "QT_RETRIED=0"

echo.
echo  ==============================================
echo    VYTRIX - build automatico
echo  ==============================================
echo    O que faltar sera instalado automaticamente.
echo    O Windows pode pedir permissao de administrador.

if /i "%~1"=="clean" (
    echo.
    echo  A apagar a pasta Build...
    if exist "%BUILD_DIR%" rmdir /s /q "%BUILD_DIR%"
)

rem ---------------------------------------------------------- 1. CMake
call :step "1/6" "CMake"
call :find_cmake
if defined CMAKE_OK goto :cmake_ok
call :auto_winget "CMake" "Kitware.CMake" ""
if errorlevel 1 goto :fail
call :find_cmake
if not defined CMAKE_OK goto :fail_restart
:cmake_ok
for /f "tokens=*" %%V in ('cmake --version ^| findstr /i "version"') do echo     OK - %%V

rem ---------------------------------------------------------- 2. Visual Studio / MSVC
call :step "2/6" "Compilador MSVC (Visual Studio 2022 Build Tools)"
set "VSWHERE=%PF86%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSINSTALLER=%PF86%\Microsoft Visual Studio\Installer\setup.exe"
:find_vs
call :query_vs req
if defined VS_PATH goto :vs_ok
if "%VS_RETRIED%"=="1" goto :fail_vs
set "VS_RETRIED=1"
call :query_vs any
if defined VS_PATH goto :vs_modify
echo     MSVC nao encontrado. A instalar ^(pode demorar varios minutos^)...
call :auto_winget "Visual Studio 2022 Build Tools (C++)" "Microsoft.VisualStudio.2022.BuildTools" "--passive --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
if errorlevel 1 goto :fail
goto :find_vs
:vs_modify
echo     Build Tools encontrado, mas sem o componente C++. A adicionar ^(pode demorar^)...
start /wait "" "%VSINSTALLER%" modify --installPath "%VS_PATH%" --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended --passive --norestart
goto :find_vs
:vs_ok
echo     OK - %VS_PATH%

rem ---------------------------------------------------------- 3. Qt 6
call :step "3/6" "Qt 6 (%QT_VERSION%)"
:find_qt
set "QT_PREFIX="
if defined QT_DIR if exist "%QT_DIR%\bin\windeployqt.exe" set "QT_PREFIX=%QT_DIR%"
if not defined QT_PREFIX (
    for %%R in ("%QT_INSTALL_ROOT%" "D:\Qt" "%USERPROFILE%\Qt") do (
        for /d %%D in ("%%~R\6.*") do (
            if exist "%%D\%QT_FOLDER%\bin\windeployqt.exe" set "QT_PREFIX=%%D\%QT_FOLDER%"
        )
    )
)
if defined QT_PREFIX goto :qt_ok
if "%QT_RETRIED%"=="1" goto :fail_qt
set "QT_RETRIED=1"
call :install_qt
if errorlevel 1 goto :fail_qt
goto :find_qt
:qt_ok
echo     OK - %QT_PREFIX%

rem ---------------------------------------------------------- 4. Configurar
call :step "4/6" "A configurar o projeto"
cmake -S "%~dp0." -B "%BUILD_DIR%" -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="%QT_PREFIX%" -DVYTRIX_BUILD_TESTS=ON -DVYTRIX_UPDATE_MANIFEST_URL="%VYTRIX_UPDATE_MANIFEST_URL%" -DVYTRIX_UPDATE_SIGNER_SUBJECT="%VYTRIX_UPDATE_SIGNER_SUBJECT%"
if errorlevel 1 goto :fail_build

rem ---------------------------------------------------------- 5. Compilar
call :step "5/6" "A compilar todos os modulos (%CONFIG%)"
cmake --build "%BUILD_DIR%" --config %CONFIG% --parallel
if errorlevel 1 goto :fail_build

rem Executar as suites portaveis antes de empacotar a aplicacao.
ctest --test-dir "%BUILD_DIR%" -C %CONFIG% --output-on-failure
if errorlevel 1 goto :fail_build

if not exist "%BUILD_DIR%\%CONFIG%\VYTRIX.exe" (
    echo     VYTRIX.exe nao foi gerado.
    goto :fail_build
)

rem ---------------------------------------------------------- 6. Dist
call :step "6/6" "A organizar a distribuicao em Dist\VYTRIX"
if exist "%DIST_DIR%" rmdir /s /q "%DIST_DIR%"
mkdir "%DIST_DIR%"
copy /y "%BUILD_DIR%\%CONFIG%\VYTRIX.exe" "%DIST_DIR%\" >nul
if not exist "%BUILD_DIR%\%CONFIG%\VytrixService.exe" (
    echo     [ERRO] VytrixService.exe nao foi gerado.
    goto :fail_build
)
if not exist "%BUILD_DIR%\%CONFIG%\VytrixRecovery.exe" (
    echo     [ERRO] VytrixRecovery.exe nao foi gerado.
    goto :fail_build
)
if not exist "%BUILD_DIR%\%CONFIG%\VYTRIXUpdater.exe" (
    echo     [ERRO] VYTRIXUpdater.exe nao foi gerado.
    goto :fail_build
)
copy /y "%BUILD_DIR%\%CONFIG%\VYTRIXUpdater.exe" "%DIST_DIR%\" >nul
copy /y "%BUILD_DIR%\%CONFIG%\VytrixService.exe" "%DIST_DIR%\" >nul
copy /y "%BUILD_DIR%\%CONFIG%\VytrixRecovery.exe" "%DIST_DIR%\" >nul
if exist "%~dp0Assets" xcopy "%~dp0Assets" "%DIST_DIR%\Assets\" /e /i /y /q >nul

"%QT_PREFIX%\bin\windeployqt.exe" --release --compiler-runtime --no-translations --qmldir "%~dp0UI" "%DIST_DIR%\VYTRIX.exe"
if errorlevel 1 goto :fail_build

rem O QSQLITE e carregado dinamicamente; garantir a copia do plugin para o histórico de benchmarks.
if exist "%QT_PREFIX%\plugins\sqldrivers\qsqlite.dll" (
    if not exist "%DIST_DIR%\sqldrivers" mkdir "%DIST_DIR%\sqldrivers"
    copy /y "%QT_PREFIX%\plugins\sqldrivers\qsqlite.dll" "%DIST_DIR%\sqldrivers\qsqlite.dll" >nul
    echo     OK - plugin Qt SQLite copiado.
) else (
    echo     AVISO - plugin Qt SQLite nao encontrado; o VYTRIX usara fallback JSON para os benchmarks.
)

echo.
echo  ==============================================
echo    CONCLUIDO
echo    %DIST_DIR%\VYTRIX.exe
echo  ==============================================

if /i "%~1"=="run" start "" "%DIST_DIR%\VYTRIX.exe"
echo.
if not "%VYTRIX_NO_PAUSE%"=="1" pause
exit /b 0


rem ============================================================
rem  Sub-rotinas
rem ============================================================
:step
echo.
echo  [%~1] %~2
exit /b 0

:query_vs
set "VS_PATH="
if not exist "%VSWHERE%" exit /b 0
if exist "%TEMP%\vytrix_vs.txt" del "%TEMP%\vytrix_vs.txt"
if "%~1"=="any" goto :q_any
"%VSWHERE%" -latest -products * -version "[17.0,18.0)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath > "%TEMP%\vytrix_vs.txt" 2>nul
goto :q_read
:q_any
"%VSWHERE%" -latest -products * -version "[17.0,18.0)" -property installationPath > "%TEMP%\vytrix_vs.txt" 2>nul
:q_read
if exist "%TEMP%\vytrix_vs.txt" set /p VS_PATH=<"%TEMP%\vytrix_vs.txt"
exit /b 0

:find_cmake
set "CMAKE_OK="
where cmake >nul 2>nul
if not errorlevel 1 set "CMAKE_OK=1" & exit /b 0
if exist "%ProgramFiles%\CMake\bin\cmake.exe" (
    set "PATH=%ProgramFiles%\CMake\bin;%PATH%"
    set "CMAKE_OK=1"
)
exit /b 0

:auto_winget
where winget >nul 2>nul
if errorlevel 1 (
    echo.
    echo  [ERRO] O winget nao esta disponivel neste Windows.
    echo         Atualiza o "Instalador de Aplicacoes" na Microsoft Store e executa o build.bat outra vez.
    exit /b 1
)
echo     A instalar %~1 ...
if "%~3"=="" (
    winget install --id %~2 -e --silent --accept-package-agreements --accept-source-agreements
) else (
    winget install --id %~2 -e --accept-package-agreements --accept-source-agreements --override "%~3"
)
rem 0x8A15002B = ja instalado / nada para atualizar: nao e erro
if "%errorlevel%"=="0" exit /b 0
if "%errorlevel%"=="-1978335189" exit /b 0
echo  [ERRO] A instalacao de %~1 falhou ^(codigo %errorlevel%^).
exit /b 1

:find_python
set "PYEXE="
python --version >nul 2>nul
if not errorlevel 1 set "PYEXE=python" & exit /b 0
py -3 --version >nul 2>nul
if not errorlevel 1 set "PYEXE=py -3" & exit /b 0
for %%P in ("%LocalAppData%\Programs\Python\Python313\python.exe" "%LocalAppData%\Programs\Python\Python312\python.exe" "%ProgramFiles%\Python312\python.exe") do (
    if exist "%%~P" set "PYEXE="%%~P""
)
exit /b 0

:install_qt
echo     Qt nao encontrado. A instalar o Qt %QT_VERSION% em %QT_INSTALL_ROOT% ^(pode demorar^)...
call :find_python
if defined PYEXE goto :have_python
call :auto_winget "Python 3.12 (necessario so para instalar o Qt)" "Python.Python.3.12" ""
if errorlevel 1 exit /b 1
call :find_python
if not defined PYEXE (
    echo  [!] Python instalado, mas ainda nao esta no PATH. Fecha esta janela e executa o build.bat outra vez.
    exit /b 1
)
:have_python
%PYEXE% -m pip install --user --upgrade aqtinstall
if errorlevel 1 exit /b 1
%PYEXE% -m aqt install-qt windows desktop %QT_VERSION% %QT_ARCH% -O "%QT_INSTALL_ROOT%"
exit /b %errorlevel%

:fail_vs
echo.
echo  [ERRO] O MSVC nao ficou disponivel. Se o instalador pediu reinicio, reinicia o PC e executa o build.bat outra vez.
goto :fail

:fail_qt
echo.
echo  [ERRO] Nao foi possivel instalar o Qt automaticamente. Ve as mensagens acima.
echo         Alternativa: instala o Qt %QT_VERSION% ^(MSVC 2022 64-bit^) e define QT_DIR, por exemplo:
echo         set QT_DIR=C:\Qt\%QT_VERSION%\msvc2022_64
goto :fail

:fail_restart
echo.
echo  [!] A instalacao terminou, mas o Windows ainda nao atualizou o PATH.
echo      Fecha esta janela e executa o build.bat outra vez.
goto :fail

:fail_build
echo.
echo  [ERRO] O build falhou. Copia as mensagens acima e envia-as para correcao.

:fail
echo.
if not "%VYTRIX_NO_PAUSE%"=="1" pause
exit /b 1
