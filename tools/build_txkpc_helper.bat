@echo off
rem Builds the TxK 2015 PC beta helper (src\txkpc): 32-bit xinput1_3.dll with the collection's menu, into
rem build\txkpc\. The launcher copies it into the patched game copy (userdata\txk_pc\Game) before each start.
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
if exist "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" (
  call "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
) else (
  call "%ProgramFiles(x86)%\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
)
set "B=%~dp0..\build_txkpc"
if not exist "%B%\build.ninja" cmake -S "%~dp0..\src\txkpc" -B "%B%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl || exit /b 1
cmake --build "%B%" || exit /b 1
if not exist "%~dp0..\build\txkpc" mkdir "%~dp0..\build\txkpc"
copy /y "%B%\xinput1_3.dll" "%~dp0..\build\txkpc\xinput1_3.dll" >nul || exit /b 1
echo built build\txkpc\xinput1_3.dll
