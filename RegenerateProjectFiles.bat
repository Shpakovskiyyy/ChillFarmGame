@echo off
rem Refreshes the IDE project files after a branch switch or merge. Deletes nothing.
setlocal

set "ProjectFile=%~dp0ChillFarmGame.uproject"

rem Ask Windows where the version selector is; it picks the engine from the .uproject.
set "VersionSelector="
for /f tokens^=2^ delims^=^" %%s in ('reg query "HKCR\Unreal.ProjectFile\shell\rungenproj\command" /ve 2^>nul') do set "VersionSelector=%%s"

if not defined VersionSelector (
    echo UnrealVersionSelector is not registered. Start the Epic Games Launcher once and retry.
    exit /b 1
)

echo Generating project files...
"%VersionSelector%" /projectfiles "%ProjectFile%"
if errorlevel 1 (
    echo Project file generation failed.
    exit /b 1
)

echo Finished.
