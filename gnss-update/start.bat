@echo off
chcp 65001 >nul
cd /d "%~dp0"
set PYTHONUTF8=1
if not exist "at6668_kit.py" (
  echo Please extract the whole zip first, then run start.bat in the extracted folder.
  pause
  exit /b 1
)
if not exist ".venv\Scripts\python.exe" (
  py -3 -c "import sys; sys.exit(sys.version_info < (3, 11))" 2>nul
  if errorlevel 1 (
    echo Python 3.11 or newer is required: https://www.python.org/downloads/
    pause
    exit /b 1
  )
  echo Preparing... first time only
  py -3 -m venv .venv
)
".venv\Scripts\python.exe" -m pip install --disable-pip-version-check -q -r requirements.txt
if errorlevel 1 (
  echo Setup failed. Check the internet connection and run again.
  pause
  exit /b 1
)
".venv\Scripts\python.exe" at6668_kit.py
pause
