@echo off
rem Build mmw.exe (Madmom wrapper) using PyInstaller
rem Requires: Python 3.8+, pip, and pyinstaller installed

echo Installing dependencies...
pip install -r requirements.txt

echo Installing PyInstaller...
pip install pyinstaller

echo Building mmw.exe...
pyinstaller --onefile --name mmw analyze.py

echo.
echo Build complete: dist\mmw.exe
echo Copy mmw.exe to the same folder as Quantaudio.exe
pause
