@echo off
echo Installiere VocalAutoMix nach "%CommonProgramFiles%\VST3" ...
xcopy /E /I /Y "%~dp0VocalAutoMix.vst3" "%CommonProgramFiles%\VST3\VocalAutoMix.vst3"
echo.
echo Fertig. Jetzt FL Studio: Options - Manage plugins - Find plugins.
pause
