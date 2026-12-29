@echo off

setlocal
REM this builds zlib and libpng (with the APNG patch) and replaces the libs in the JPEGView src folder

SET XSRC_DIR=%~dp0..\..\src\JPEGView\libpng-apng
SET XPATCH_DIR=%~dp0..\third_party\libpng-apng.src-patch
SET XOUT_DIR=%~dp0libpng-apng
SET XPNG_SRC=%XOUT_DIR%\src

IF EXIST "%XOUT_DIR%" (
	echo libpng-apng output exists, please delete folder before trying to build
	exit /b 1
)

REM the patch is applied to a copy, so the submodule stays clean
echo + Copy libpng and apply the APNG patch
xcopy /e /i /q /h "%XPATCH_DIR%\libpng" "%XPNG_SRC%" >nul
IF ERRORLEVEL 1 exit /b 1
"%ProgramFiles%\Git\usr\bin\patch.exe" -d "%XPNG_SRC%" -p1 --forward --binary -i "%XPATCH_DIR%\libpng-apng\libpng-1.6.59-apng.patch"
IF ERRORLEVEL 1 exit /b 1

call :BUILD_COPY_PNG x86 lib
IF ERRORLEVEL 1 exit /b 1
call :BUILD_COPY_PNG x64 lib64
IF ERRORLEVEL 1 exit /b 1

REM png.h must match the lib: 1.6.45 changed the value of PNG_INFO_acTL, and an old header silently disables APNG
copy /y "%XPNG_SRC%\png.h" "%XSRC_DIR%\include\"
IF ERRORLEVEL 1 exit /b 1
copy /y "%XPNG_SRC%\pngconf.h" "%XSRC_DIR%\include\"
IF ERRORLEVEL 1 exit /b 1
copy /y "%XOUT_DIR%\x64\libpng\pnglibconf.h" "%XSRC_DIR%\include\"
IF ERRORLEVEL 1 exit /b 1
copy /y "%XOUT_DIR%\x64\dist\include\zlib.h" "%XSRC_DIR%\include\"
IF ERRORLEVEL 1 exit /b 1
copy /y "%XOUT_DIR%\x64\dist\include\zconf.h" "%XSRC_DIR%\include\"
IF ERRORLEVEL 1 exit /b 1

exit /b 0



:BUILD_COPY_PNG
setlocal

SET XBUILD_DIR=%XOUT_DIR%\%1
SET XDIST_DIR=%XBUILD_DIR%\dist
SET XCMAKE_ARGS=-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_DEFAULT_CMP0091=NEW -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded

call "%~dp0vs-init.bat" %1

cmake.exe %XCMAKE_ARGS% -DZLIB_BUILD_SHARED=OFF -DZLIB_BUILD_TESTING=OFF -DCMAKE_INSTALL_PREFIX="%XDIST_DIR%" -S "%XPATCH_DIR%\zlib" -B "%XBUILD_DIR%\zlib"
IF ERRORLEVEL 1 exit /b 1
cmake.exe --build "%XBUILD_DIR%\zlib" --target install
IF ERRORLEVEL 1 exit /b 1

cmake.exe %XCMAKE_ARGS% -DPNG_SHARED=OFF -DPNG_TESTS=OFF -DPNG_TOOLS=OFF -DZLIB_INCLUDE_DIR="%XDIST_DIR%\include" -DZLIB_LIBRARY="%XDIST_DIR%\lib\libzs.lib" -S "%XPNG_SRC%" -B "%XBUILD_DIR%\libpng"
IF ERRORLEVEL 1 exit /b 1
cmake.exe --build "%XBUILD_DIR%\libpng"
IF ERRORLEVEL 1 exit /b 1

copy /y "%XBUILD_DIR%\libpng\libpng16_static.lib" "%XSRC_DIR%\%2\libpng16.lib"
IF ERRORLEVEL 1 exit /b 1
copy /y "%XDIST_DIR%\lib\libzs.lib" "%XSRC_DIR%\%2\zlib.lib"
IF ERRORLEVEL 1 exit /b 1

exit /b 0
