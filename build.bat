@echo off
setlocal
set "Builder=D:\GameDev\UE_5.8\Engine\Build\BatchFiles\Build.bat"
set "Project=%~dp0target.uproject"
echo Building targetEditor - Win64 Development...
call "%Builder%" targetEditor Win64 Development -Project="%Project%" -WaitMutex
set "BuildResult=%errorlevel%"
echo.
if "%BuildResult%"=="0" (
    echo Build succeeded.
) else (
    echo Build failed with exit code %BuildResult%.
)
pause
exit /b %BuildResult%
