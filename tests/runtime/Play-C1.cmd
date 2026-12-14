@echo off
setlocal
cd /d "%~dp0Game Root" || exit /b 1
if not exist "left4dead2.exe" exit /b 2
if not exist "enhanced\packs\local\materials.kv" exit /b 3
set "map=c1m1_hotel"
echo C1 - local DX11 preview / E, B and R use quality 3
echo 1  Hotel   [campaign start]
echo 2  Streets
echo 3  Mall
echo 4  Atrium
echo R  Record campaign events from Hotel (enhanced)
echo Q  Exit
choice /c 1234RQ /n /m "Choose chapter [1-4, R, Q]: "
if errorlevel 6 exit /b 0
if errorlevel 5 goto record
if errorlevel 4 (set "map=c1m4_atrium") else if errorlevel 3 (set "map=c1m3_mall") else if errorlevel 2 (set "map=c1m2_streets")
echo E  Enhanced pack     B  Original materials     S  Saved settings with pack
echo 3  Stock quality 3 / AA off     0  Stock quality 0 / AA off     Q  Exit
choice /c EBS30Q /n /m "Choose materials [E, B, S, 3, 0, Q]: "
if errorlevel 6 exit /b 0
if errorlevel 4 (
    set "pack=empty-packs"
    set "quality=-dx11quality 3 -dx11smaa 0"
    if errorlevel 5 set "quality=-dx11quality 0 -dx11smaa 0"
    goto play
)
set "quality=-dx11quality 3"
if errorlevel 3 (
    set "quality="
    set "pack=enhanced\packs"
    goto play
)
if errorlevel 2 (set "pack=empty-packs") else (set "pack=enhanced\packs")
:play
if not exist "%pack%\" exit /b 4
start "" "%CD%\left4dead2.exe" -game left4dead2 -localbaseline -insecure -windowed -noborder -w 2560 -h 1440 -novid -nojoy -condebug %quality% -pbrpackroot "%CD%\%pack%" +sv_lan 1 +map %map% coop
exit /b %errorlevel%
:record
set "trace=c1-session-%RANDOM%-%RANDOM%.log"
if exist "left4dead2\%trace%" exit /b 5
if exist "left4dead2\%trace%.previous" exit /b 5
if exist "left4dead2\console.log" (
    ren "left4dead2\console.log" "%trace%.previous" || exit /b 6
)
echo Recording server events to left4dead2\%trace%
start "" /wait "%CD%\left4dead2.exe" -game left4dead2 -localbaseline -insecure -c1audit -windowed -noborder -w 2560 -h 1440 -novid -nojoy -condebug -dx11quality 3 +sv_lan 1 +map c1m1_hotel coop
set "result=%errorlevel%"
if exist "left4dead2\console.log" (
    ren "left4dead2\console.log" "%trace%" || exit /b 7
)
if exist "left4dead2\%trace%.previous" (
    ren "left4dead2\%trace%.previous" "console.log" || exit /b 8
)
if not exist "left4dead2\%trace%" exit /b 9
exit /b %result%
