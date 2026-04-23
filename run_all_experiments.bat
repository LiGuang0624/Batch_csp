@echo off
REM 批量运行所有数据集的实验
REM 用法: run_all_experiments.bat [program_name]

set PROGRAM_NAME=%1
if "%PROGRAM_NAME%"=="" set PROGRAM_NAME=csp.exe

echo 开始运行批量实验...
echo 程序: %PROGRAM_NAME%
echo 数据集: CA-AstroPh, Email, Amazon, Youtube, WikiTalk
echo.

REM 为每个数据集创建结果目录
if not exist "results\CA-AstroPh" mkdir "results\CA-AstroPh"
if not exist "results\Email" mkdir "results\Email"
if not exist "results\Amazon" mkdir "results\Amazon"
if not exist "results\Youtube" mkdir "results\Youtube"
if not exist "results\WikiTalk" mkdir "results\WikiTalk"

REM 启动所有数据集的实验（后台进程）
echo 启动数据集 CA-AstroPh 的实验...
start /B cmd /C "%PROGRAM_NAME% -d 0 > results\CA-AstroPh\nohup.out 2>&1"
echo 数据集 CA-AstroPh 已启动
timeout /t 1 /nobreak > nul

echo 启动数据集 Email 的实验...
start /B cmd /C "%PROGRAM_NAME% -d 1 > results\Email\nohup.out 2>&1"
echo 数据集 Email 已启动
timeout /t 1 /nobreak > nul

echo 启动数据集 Amazon 的实验...
start /B cmd /C "%PROGRAM_NAME% -d 2 > results\Amazon\nohup.out 2>&1"
echo 数据集 Amazon 已启动
timeout /t 1 /nobreak > nul

echo 启动数据集 Youtube 的实验...
start /B cmd /C "%PROGRAM_NAME% -d 3 > results\Youtube\nohup.out 2>&1"
echo 数据集 Youtube 已启动
timeout /t 1 /nobreak > nul

echo 启动数据集 WikiTalk 的实验...
start /B cmd /C "%PROGRAM_NAME% -d 4 > results\WikiTalk\nohup.out 2>&1"
echo 数据集 WikiTalk 已启动
timeout /t 1 /nobreak > nul

echo.
echo 所有实验已启动！
echo 使用以下命令查看进度：
echo   查看进程: tasklist | findstr csp
echo   查看日志: type results\DATASET_NAME\nohup.out
echo.
echo 提可以使用 Ctrl+C 终止所有实验
