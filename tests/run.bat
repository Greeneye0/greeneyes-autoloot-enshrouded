@echo off
rem Builds and runs the offline tests (no game needed).
setlocal
cd /d "%~dp0.."
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist build mkdir build
if not exist build\tests mkdir build\tests
for %%t in (tests\*_test.cpp) do (
    cl /nologo /std:c++20 /utf-8 /EHsc /W4 /Fobuild\tests\ %%t /Fe:build\tests\%%~nt.exe || exit /b 1
    build\tests\%%~nt.exe || exit /b 1
)
