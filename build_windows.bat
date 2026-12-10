@echo off
setlocal
mkdir build 2>nul
cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1
cmake --build . --config Release
if errorlevel 1 exit /b 1
echo.
echo Build complete! Run ascii_knight_souls.exe from build\Release\ (or build\).
endlocal
