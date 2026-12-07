@echo off
rem Шаг 1 из 2: сборка Horizon или Hermes. Двойной клик откроет выбор ОС и панели.
chcp 65001 >nul
cd /d "%~dp0"
set "PYCMD="
py -3.13 --version >nul 2>&1 && set "PYCMD=py -3.13"
if not defined PYCMD ( py --version >nul 2>&1 && set "PYCMD=py" )
if not defined PYCMD ( python --version >nul 2>&1 && set "PYCMD=python" )
if not defined PYCMD (
  echo Не найден Python 3.10-3.14 через py или python ^(лучше 3.13^).
  echo Скачай "Windows installer (64-bit)" с https://www.python.org/downloads/ и повтори.
  pause & exit /b 1
)
%PYCMD% tools\build\build.py %* || (echo: & echo СБОРКА НЕ УДАЛАСЬ & pause & exit /b 1)
echo: & echo ШАГ 1 ГОТОВ. Дальше: package.bat
pause
