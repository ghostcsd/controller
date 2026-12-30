@echo off
cd /d "%~dp0"
cmake -B build -A x64 || goto :end
cmake --build build --config Release || goto :end
copy /y build\Release\Controller.exe . && echo Done: Controller.exe
:end
pause
