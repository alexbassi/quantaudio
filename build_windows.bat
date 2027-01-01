@echo off
rem Richiede: Visual Studio 2022 (carico "Sviluppo desktop con C++"), CMake 3.22+, Git.
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 || goto :err
cmake --build build --config Release --parallel || goto :err
ctest --test-dir build -C Release --output-on-failure || goto :err
echo.
echo Plugin:     build\Quantaudio_artefacts\Release\VST3\Quantaudio.vst3
echo Standalone: build\Quantaudio_artefacts\Release\Standalone\Quantaudio.exe
echo Copia la cartella Quantaudio.vst3 in "C:\Program Files\Common Files\VST3"
pause
exit /b 0
:err
echo Compilazione fallita.
pause
exit /b 1
