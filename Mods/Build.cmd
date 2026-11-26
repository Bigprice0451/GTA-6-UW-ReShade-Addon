@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
pushd "%~dp0" || exit /b 1
rc /nologo Version.rc || exit /b 1
cl /nologo /W4 /O2 /EHsc /LD /std:c++17 /Ireshade-sdk\include /Ireshade-sdk\deps\imgui PcControls.cpp Version.res user32.lib /link /out:CoolFoxControls.addon64
exit /b %errorlevel%
