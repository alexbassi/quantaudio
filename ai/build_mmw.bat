@echo off
rem Build mmw.exe (Madmom wrapper) using PyInstaller
rem Requires: Python 3.8+, py launcher installed

echo Installing dependencies...
py -m pip install -r requirements.txt

echo Installing PyInstaller...
py -m pip install pyinstaller

echo Building mmw.exe...
py -m PyInstaller --onefile --name mmw analyze.py

echo.
echo Build complete: dist\mmw.exe
echo Copy mmw.exe to the same folder as Quantaudio.exe
pause
