@echo off
echo ========================================
echo  Document Scanner - Build Script
echo ========================================
echo.

where cmake >nul 2>nul
if %errorlevel% neq 0 (
    echo ERROR: CMake not found. Please install CMake and add it to PATH.
    echo Download: https://cmake.org/download/
    pause
    exit /b 1
)

echo [1/4] Creating build directory...
if not exist "build" mkdir build
cd build

echo.
echo [2/4] Configuring with CMake...
cmake .. -DCMAKE_PREFIX_PATH="C:/Qt/6.x.x/msvc2019_64"
if %errorlevel% neq 0 (
    echo ERROR: CMake configuration failed.
    echo Make sure Qt6 and OpenCV are properly installed.
    cd ..
    pause
    exit /b 1
)

echo.
echo [3/4] Building project...
cmake --build . --config Release
if %errorlevel% neq 0 (
    echo ERROR: Build failed.
    cd ..
    pause
    exit /b 1
)

echo.
echo [4/4] Copying scripts...
if not exist "Release/scripts" mkdir Release\scripts
xcopy /E /I /Y "..\scripts\*" "Release\scripts\"

echo.
echo ========================================
echo  Build Complete!
echo ========================================
echo.
echo Executable: build\Release\DocumentScanner.exe
echo.
cd ..
pause
