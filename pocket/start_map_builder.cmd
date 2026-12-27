@echo off
setlocal
set "PATH=%~dp0tools;%PATH%"
where py >nul 2>nul
if errorlevel 1 (
  echo Install a full Windows Python with Tcl/Tk and the Python launcher.
  pause
  exit /b 1
)
py -3 -B "%~dp0pocket\map_builder.py"
if errorlevel 1 pause
