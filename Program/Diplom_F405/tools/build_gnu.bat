@echo off
where py.exe >nul 2>nul
if errorlevel 1 (
    python "%~dp0build_gnu.py" %*
) else (
    py -3 "%~dp0build_gnu.py" %*
)
exit /b %errorlevel%
