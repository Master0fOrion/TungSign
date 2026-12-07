@echo off
rem Builds pc\dist\TungSign.exe (Windows 10/11, 64-bit). Needs Python 3.9+.
cd /d "%~dp0"
python -m pip install -r requirements.txt pyinstaller || exit /b 1
for /f "delims=" %%p in ('python -c "import palmlink;print(palmlink._DLL)"') do set DLL=%%p
python -m PyInstaller --noconfirm --onefile --windowed --name TungSign --icon icon.ico ^
  --add-data "icon.ico;." --add-binary "%DLL%;." --hidden-import pystray._win32 tungsign.py || exit /b 1
echo.
echo Done: %~dp0dist\TungSign.exe
