@echo off
rem Builds the Space Giraffe helper (src\sg\d3d9_proxy.cpp): 32-bit, as build\sg\d3d9.dll. Copy it next to
rem SpaceGiraffePC.exe (Steam app 27800), with sg_helper.txt for the settings.
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
set "SG_VS="
for /f "usebackq tokens=*" %%i in (`vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "SG_VS=%%i"
if not defined SG_VS (
  echo Visual Studio C++ x86 tools are required.
  exit /b 1
)
call "%SG_VS%\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1 || exit /b 1
set "SRC=%~dp0..\src\sg"
set "OUT=%~dp0..\build\sg"
set "SG_XR_FLAGS="
set "SG_XR_LIBS="
set "SG_XR_ENABLED=0"
if "%~1"=="--openxr" (
  if not exist "%~2\include\openxr\openxr.h" (
    echo Supply the extracted OpenXR.Loader SDK root.
    exit /b 1
  )
  set "SG_XR_FLAGS=/DSG_OPENXR=1 /I"%~2\include""
  set "SG_XR_LIBS="%~2\native\Win32\release\lib\openxr_loader.lib" d3d11.lib dxgi.lib"
  set "SG_XR_ENABLED=1"
)
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /std:c++17 /O2 /MT /LD /EHsc /D_CRT_SECURE_NO_WARNINGS %SG_XR_FLAGS% ^
   "%SRC%\d3d9_proxy.cpp" "%SRC%\render_probe.cpp" "%SRC%\stereo_renderer.cpp" "%SRC%\openxr_bridge.cpp" "%SRC%\gamepad_input.cpp" ^
   /Fo"%OUT%\\" /Fe"%OUT%\d3d9.dll" /link /DEF:"%SRC%\d3d9_proxy.def" user32.lib winmm.lib dxguid.lib %SG_XR_LIBS% || exit /b 1
if "%SG_XR_ENABLED%"=="1" copy /y "%~2\native\Win32\release\bin\openxr_loader.dll" "%OUT%\openxr_loader.dll" >nul || exit /b 1
>"%OUT%\openxr_enabled.txt" echo %SG_XR_ENABLED%
