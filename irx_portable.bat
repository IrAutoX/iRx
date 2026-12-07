@echo off
%~d0
cd /d %~p0
start "" bin_win32\iRx_Client.exe --home=profile --init %1 %2 %3 %4 %5
