@echo off
rem Builds the DEV variant into bin-dev\dinput8.dll: adds the AutoLootTest export that Quick
rem Deposit's dev bridge uses to drive the window. Never ship it: package only bin\dinput8.dll.
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist build-dev mkdir build-dev
if not exist bin-dev mkdir bin-dev
ml64 /nologo /c /Fo build-dev\proxy_stubs.obj src\proxy_stubs.asm || exit /b 1
cl /nologo /std:c++20 /O2 /MT /W4 /EHsc /DUNICODE /D_CRT_SECURE_NO_WARNINGS /DGREENEYE_INPUT_TEST /DGREENEYE_INPUT_FOCUS_SITE /DAL_DEV /utf-8 /MP /Fobuild-dev\ /c src\*.cpp || exit /b 1
link /nologo /DLL /OUT:bin-dev\dinput8.dll /DEF:src\dinput8.def build-dev\*.obj user32.lib kernel32.lib || exit /b 1
rem The same DLL for the Greeneye Loader (tools\hot-reload.ps1 auto-loot -Dev).
if not exist bin-dev\loader mkdir bin-dev\loader
copy /y bin-dev\dinput8.dll bin-dev\loader\auto-loot.dll >nul || exit /b 1
copy /y mod.json bin-dev\loader\mod.json >nul || exit /b 1
echo Built bin-dev\dinput8.dll and bin-dev\loader\auto-loot.dll (DEV - bridge test entry included)
