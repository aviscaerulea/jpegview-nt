@echo off

setlocal
REM this builds plutovg and lunasvg and replaces the libs in the JPEGView src folder (x64 only)

SET XSRC_DIR=%~dp0..\..\src\JPEGView\lunasvg
SET XLIB_DIR=%~dp0..\third_party
SET XOUT_DIR=%~dp0lunasvg
SET XOPTIONS=-G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DCMAKE_POLICY_DEFAULT_CMP0091=NEW -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded

IF EXIST "%XOUT_DIR%" (
	echo lunasvg output exists, please delete folder before trying to build
	exit /b 1
)

call "%~dp0vs-init.bat" x64

REM lunasvg bundles an older plutovg, the separate submodule replaces it
cmake -S "%XLIB_DIR%\plutovg" -B "%XOUT_DIR%\plutovg" %XOPTIONS% -DPLUTOVG_BUILD_EXAMPLES=OFF -DCMAKE_INSTALL_PREFIX="%XOUT_DIR%\install"
IF ERRORLEVEL 1 exit /b 1
cmake --build "%XOUT_DIR%\plutovg" --target install
IF ERRORLEVEL 1 exit /b 1

cmake -S "%XLIB_DIR%\lunasvg" -B "%XOUT_DIR%\lunasvg" %XOPTIONS% -DLUNASVG_BUILD_EXAMPLES=OFF -DUSE_SYSTEM_PLUTOVG=ON -DCMAKE_PREFIX_PATH="%XOUT_DIR%\install"
IF ERRORLEVEL 1 exit /b 1
cmake --build "%XOUT_DIR%\lunasvg"
IF ERRORLEVEL 1 exit /b 1

copy /y "%XOUT_DIR%\install\lib\plutovg.lib" "%XSRC_DIR%\lib64"
IF ERRORLEVEL 1 exit /b 1
copy /y "%XOUT_DIR%\lunasvg\lunasvg.lib" "%XSRC_DIR%\lib64"
IF ERRORLEVEL 1 exit /b 1
copy /y "%XLIB_DIR%\lunasvg\include\lunasvg.h" "%XSRC_DIR%\include"
IF ERRORLEVEL 1 exit /b 1

exit /b 0
