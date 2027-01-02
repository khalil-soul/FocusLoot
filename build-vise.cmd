@echo off
setlocal
rem Run from an x64 Visual Studio developer prompt with the ViceHook SDK and VISE checkout.
cd /d "%~dp0"
if not exist build mkdir build
set "flags=/nologo /std:c++17 /EHsc /O2 /MT /utf-8 /DNDEBUG /Isrc /Fo:build/"
set "includes=/I"%~1\inc" /I"%~2\sdk\include" /I"%~2\core\include""
for %%t in (test routing_test hud_test menu_test layers_test hotkey_test wall_test vise_test) do (
    cl %flags% %includes% tests\%%t.cpp /Fe:build\%%t.exe || exit /b 1
    build\%%t.exe || exit /b 1
)
cl %flags% %includes% /LD src\FocusLoot.cpp "%~1\lib\ViceHook.lib" /link /implib:build\FocusLoot.lib /out:build\FocusLoot.asi || exit /b 1
cl %flags% %includes% /LD src\Vise.cpp /link /implib:build\Vise.lib /out:build\FocusLoot.VISE.asi || exit /b 1
