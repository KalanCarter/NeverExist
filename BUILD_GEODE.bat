@echo off
setlocal
cd /d "%~dp0"
where geode >nul 2>&1 || goto missing
if not defined GEODE_SDK goto missing
if not defined GEODE_BINDINGS_REPO_PATH if exist "%~dp0bindings\CMakeLists.txt" set "GEODE_BINDINGS_REPO_PATH=%~dp0bindings"
geode build --ninja -- -DCMAKE_SUPPRESS_REGENERATION=ON
if errorlevel 1 goto failed
echo Build completed. Check the build directory for neverexist.smart-template.geode.
pause
exit /b 0
:missing
echo Install Geode CLI 4 or newer and set GEODE_SDK to the v6.0.0 SDK.
:failed
echo Build failed. Review the output above.
pause
exit /b 1
