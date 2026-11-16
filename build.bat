@echo off
REM Build script for Windows (MinGW/g++)
set ROOT=%~dp0
echo Building gravity simulator...
g++ -g -std=c++17 -I"%ROOT%include" -I"%ROOT%include\GLFWx64\include" "%ROOT%src\test.cpp" "%ROOT%src\glad.c" -L"%ROOT%include\GLFWx64\lib-mingw-w64" -lglfw3dll -lopengl32 -o "%ROOT%cutable.exe"
if %errorlevel% neq 0 (
  echo Build failed.
  pause
  exit /b %errorlevel%
)

REM Also build a test.exe inside src for users running from that folder
g++ -g -std=c++17 -I"%ROOT%include" -I"%ROOT%include\GLFWx64\include" "%ROOT%src\test.cpp" "%ROOT%src\glad.c" -L"%ROOT%include\GLFWx64\lib-mingw-w64" -lglfw3dll -lopengl32 -o "%ROOT%src\test.exe"
if %errorlevel% neq 0 (
  echo Secondary build (src\test.exe) failed.
  pause
  exit /b %errorlevel%
)

REM Copy runtime DLL next to executables for convenience
if exist "%ROOT%include\GLFWx64\lib-mingw-w64\glfw3.dll" (
  copy /y "%ROOT%include\GLFWx64\lib-mingw-w64\glfw3.dll" "%ROOT%" >nul
  copy /y "%ROOT%include\GLFWx64\lib-mingw-w64\glfw3.dll" "%ROOT%src\" >nul
)

echo Build succeeded.
exit /b 0
