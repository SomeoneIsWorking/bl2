# Import table of Borderlands2.exe

Build: CL 2863302, SHA-256 `1231b384…6c17`, image base `0x00400000` (see [prior art](../prior-art.md)).
Source: the Ghidra database `env-assets/ghidra/openbl2.gpr`, read with `tools/ghidra/Bl2Query.java imports`.

## Shape

- 661 imports from 31 DLLs. Ordinary IAT at `0x01617000` (start of `.rdata`).
- `PHYSXLOADER.DLL` is the only delay-loaded DLL: its six slots sit in `.data` at
  `0x019dfc7c..0x019dfc90`, filled by Ghidra-named thunks `DelayLoad_Nx*` (`0x014c80fb..0x014f9e26`).
  `FUN_00b1da80` calls `LoadLibraryW(L"PhysXLoader.dll")` itself before the first delay-loaded call.
- Game-shipped guest DLLs among the imports: `PHYSXLOADER.DLL`, `PHYSXEXTENSIONS.DLL`, `STEAM_API.DLL`,
  `BIFROST.DLL` (SHiFT/Spark social and P2P), `BINK2W32.DLL`. The rest are Windows system or
  DirectX redistributable DLLs (`D3D9`, `D3DX9_43`, `XINPUT1_3`, `X3DAUDIO1_7`, `XAPOFX1_5`, `MSVCR100`,
  `MSVCP100`).
- No `DSOUND`, `OPENGL32` or `DDRAW` import; graphics is D3D9. XAudio2 has no import of its own
  (it is a COM class); `X3DAUDIO1_7` and `XAPOFX1_5` are imported directly.

## Modules loaded by name at run time

| String | Referenced from | Use |
|---|---|---|
| `PhysXLoader.dll` | `FUN_00b1da80` (PhysX init) | `LoadLibraryW` before the delay-load thunks |
| `PhysXDevice.dll` | `FUN_00d6b0e0` | `physxDevInit`, `physxDevGetHwSelection`, `physxDevClose`: GPU PhysX detection |
| `nvapi.dll` | `FUN_01398fe0` | NVIDIA driver query |
| `ATIMGPUD.DLL`, `NVCPL.DLL` | `FUN_00eebd50` | multi-GPU / driver queries |
| `ddraw.dll` | `FUN_00eebb40` | video-memory query |
| `pixo9.dll` | `FUN_00efd8a0` | software D3D9 rasteriser, optional |
| `Wintab32.dll` | `FUN_00f1b380` | tablet input, optional |
| `PSAPI.DLL`, `ntdll.dll`, `kernel32.dll`, `ole32.dll` | various | system queries |
| `xbdm.dll`, `*Tools.dll`, `UCDebuggerSocket.dll`, `..\DebuggerInterface.dll` | dev tooling paths | not expected to load in retail |

## Imports by DLL

### ADVAPI32.DLL (4)

`GetUserNameW`, `RegCloseKey`, `RegOpenKeyExA`, `RegQueryValueExA`

### BIFROST.DLL (58)

`bifrost_account_constitute`, `bifrost_account_get`, `bifrost_account_rename`, `bifrost_account_user_add`, `bifrost_account_user_remove`, `bifrost_messaging_advertiseLobby`, `bifrost_messaging_advertisement_addProperty_int`, `bifrost_messaging_advertisement_addProperty_string`, `bifrost_messaging_createLobby`, `bifrost_messaging_findRooms`, `bifrost_messaging_getEnabled`, `bifrost_messaging_getPeersInRoom`, `bifrost_messaging_getPresence`, `bifrost_messaging_getRoomID`, `bifrost_messaging_getRoomJID`, `bifrost_messaging_getRoomParams`, `bifrost_messaging_invitePeerToRoom`, `bifrost_messaging_joinRoom`, `bifrost_messaging_leaveRoom`, `bifrost_messaging_query_addFilter_int`, `bifrost_messaging_query_addFilter_string`, `bifrost_messaging_RoomParams_getMetadata`, `bifrost_messaging_RoomParams_setMetadata`, `bifrost_messaging_sendMessage`, `bifrost_messaging_setInviteDelegate`, `bifrost_messaging_setMessageDelegate`, `bifrost_messaging_setPresence`, `bifrost_messaging_setPresenceDelegate`, `bifrost_messaging_setRoomParams`, `bifrost_p2p_connect`, `bifrost_p2p_disconnect`, `bifrost_p2p_getSocketId`, `bifrost_p2p_setConnectDelegate`, `bifrost_p2p_setDisconnectDelegate`, `bifrost_sessions_userId`, `bifrost_social_friends_accept`, `bifrost_social_friends_block`, `bifrost_social_friends_import`, `bifrost_social_friends_list`, `bifrost_social_friends_onUpdate`, `bifrost_social_friends_remove`, `bifrost_social_friends_request`, `bifrost_social_friends_unblock`, `bifrost_sockets_peekFrom`, `bifrost_sockets_recvFrom`, `bifrost_sockets_reservePort`, `bifrost_sockets_sendTo`, `bifrost_start`, `bifrost_stop`, `bifrost_tick`, `bifrost_users_displayName`, `bifrost_users_findByDisplayName`, `bifrost_users_findByFirstPartyId`, `bifrost_users_findByShiftId`, `bifrost_users_findCachedByShiftId`, `bifrost_users_findCachedSessionIds`, `bifrost_users_findSessionIds`, `bifrost_users_shiftId`

### BINK2W32.DLL (19)

`_BinkClose@4`, `_BinkDoFrame@4`, `_BinkGetFrameBuffersInfo@8`, `_BinkGetKeyFrame@12`, `_BinkGetRealtime@12`, `_BinkGetRects@4`, `_BinkGoto@12`, `_BinkNextFrame@4`, `_BinkOpen@8`, `_BinkOpenDirectSound@4`, `_BinkPause@8`, `_BinkRegisterFrameBuffers@8`, `_BinkSetIOSize@8`, `_BinkSetPan@12`, `_BinkSetSoundSystem@8`, `_BinkSetSoundTrack@8`, `_BinkSetVolume@12`, `_BinkShouldSkip@4`, `_BinkWait@4`

### D3D9.DLL (4)

`D3DPERF_BeginEvent`, `D3DPERF_EndEvent`, `D3DPERF_SetOptions`, `Direct3DCreate9`

### D3DX9_43.DLL (14)

`D3DXCheckVersion`, `D3DXCompileShader`, `D3DXCreateFontW`, `D3DXCreateSprite`, `D3DXCreateTextureFromFileW`, `D3DXDebugMute`, `D3DXDisassembleShader`, `D3DXMatrixInverse`, `D3DXMatrixMultiply`, `D3DXMatrixScaling`, `D3DXMatrixTransformation2D`, `D3DXMatrixTranslation`, `D3DXPreprocessShader`, `D3DXVec2TransformCoord`

### DBGHELP.DLL (12)

`MiniDumpWriteDump`, `StackWalk64`, `SymFunctionTableAccess64`, `SymGetLineFromAddr64`, `SymGetModuleBase64`, `SymGetModuleInfo64`, `SymGetOptions`, `SymGetSymFromAddr64`, `SymInitialize`, `SymLoadModule64`, `SymSetOptions`, `SymSetSearchPath`

### DINPUT8.DLL (1)

`DirectInput8Create`

### FAULTREP.DLL (1)

`ReportFault`

### GDI32.DLL (29)

`AddFontResourceExA`, `BitBlt`, `CreateCompatibleBitmap`, `CreateCompatibleDC`, `CreateDCA`, `CreateDIBSection`, `CreateFontIndirectW`, `CreatePen`, `CreateRectRgn`, `CreateSolidBrush`, `DeleteDC`, `DeleteObject`, `GdiFlush`, `GetDIBits`, `GetObjectW`, `GetStockObject`, `GetTextExtentPoint32W`, `LineTo`, `MoveToEx`, `OffsetViewportOrgEx`, `Rectangle`, `SelectClipRgn`, `SelectObject`, `SetBkColor`, `SetBkMode`, `SetMapMode`, `SetTextColor`, `SetViewportOrgEx`, `TextOutW`

### GDIPLUS.DLL (8)

`GdipAlloc`, `GdipCloneImage`, `GdipCreateBitmapFromStream`, `GdipCreateBitmapFromStreamICM`, `GdipCreateHBITMAPFromBitmap`, `GdipDisposeImage`, `GdipFree`, `GdiplusStartup`

### IMM32.DLL (6)

`ImmAssociateContext`, `ImmCreateContext`, `ImmDestroyContext`, `ImmGetCompositionStringW`, `ImmGetContext`, `ImmReleaseContext`

### KERNEL32.DLL (145)

`AllocConsole`, `CloseHandle`, `CompareStringA`, `CopyFileW`, `CreateDirectoryW`, `CreateEventA`, `CreateEventW`, `CreateFileW`, `CreateMutexA`, `CreatePipe`, `CreateProcessW`, `CreateSemaphoreA`, `CreateThread`, `DecodePointer`, `DeleteCriticalSection`, `DeleteFileW`, `DuplicateHandle`, `EncodePointer`, `EnterCriticalSection`, `ExitProcess`, `FileTimeToLocalFileTime`, `FileTimeToSystemTime`, `FindClose`, `FindFirstFileW`, `FindNextFileW`, `FindResourceW`, `FlushFileBuffers`, `FormatMessageW`, `FreeConsole`, `FreeLibrary`, `GetCommandLineW`, `GetComputerNameW`, `GetConsoleScreenBufferInfo`, `GetConsoleWindow`, `GetCurrentProcess`, `GetCurrentProcessId`, `GetCurrentThread`, `GetCurrentThreadId`, `GetEnvironmentVariableW`, `GetExitCodeProcess`, `GetFileAttributesW`, `GetFileSize`, `GetFileSizeEx`, `GetFileTime`, `GetFullPathNameA`, `GetFullPathNameW`, `GetLastError`, `GetLocalTime`, `GetModuleFileNameW`, `GetModuleHandleW`, `GetProcAddress`, `GetProcessAffinityMask`, `GetProcessHeap`, `GetProcessId`, `GetStartupInfoW`, `GetStdHandle`, `GetSystemDefaultLCID`, `GetSystemInfo`, `GetSystemTime`, `GetSystemTimeAsFileTime`, `GetTempPathW`, `GetTickCount`, `GetTimeZoneInformation`, `GetVersionExW`, `GlobalAlloc`, `GlobalFree`, `GlobalLock`, `GlobalMemoryStatusEx`, `GlobalUnlock`, `HeapAlloc`, `HeapFree`, `HeapSetInformation`, `InitializeCriticalSection`, `InterlockedCompareExchange`, `InterlockedDecrement`, `InterlockedExchange`, `InterlockedExchangeAdd`, `InterlockedIncrement`, `IsDebuggerPresent`, `IsProcessorFeaturePresent`, `LeaveCriticalSection`, `LoadLibraryA`, `LoadLibraryW`, `LoadResource`, `LocalAlloc`, `LockResource`, `lstrlenA`, `lstrlenW`, `MoveFileW`, `MulDiv`, `MultiByteToWideChar`, `OpenEventW`, `OpenProcess`, `OutputDebugStringA`, `OutputDebugStringW`, `PulseEvent`, `QueryPerformanceCounter`, `QueryPerformanceFrequency`, `RaiseException`, `ReadFile`, `ReleaseMutex`, `ReleaseSemaphore`, `RemoveDirectoryW`, `ResetEvent`, `ResumeThread`, `RtlCaptureContext`, `RtlCaptureStackBackTrace`, `SetConsoleCtrlHandler`, `SetConsoleScreenBufferSize`, `SetConsoleTextAttribute`, `SetConsoleTitleW`, `SetCriticalSectionSpinCount`, `SetCurrentDirectoryW`, `SetDllDirectoryW`, `SetErrorMode`, `SetEvent`, `SetFileAttributesW`, `SetFilePointer`, `SetProcessAffinityMask`, `SetStdHandle`, `SetThreadAffinityMask`, `SetThreadIdealProcessor`, `SetThreadPriority`, `SetUnhandledExceptionFilter`, `SizeofResource`, `Sleep`, `SleepEx`, `SuspendThread`, `SystemTimeToFileTime`, `TerminateProcess`, `TerminateThread`, `TlsAlloc`, `TlsGetValue`, `TlsSetValue`, `TryEnterCriticalSection`, `UnhandledExceptionFilter`, `VerifyVersionInfoW`, `VerSetConditionMask`, `VirtualAlloc`, `VirtualFree`, `WaitForMultipleObjectsEx`, `WaitForSingleObject`, `WideCharToMultiByte`, `WriteConsoleW`, `WriteFile`

### MSIMG32.DLL (1)

`AlphaBlend`

### MSVCP100.DLL (1)

`_Stofx`

### MSVCR100.DLL (173)

`__CxxFrameHandler3`, `__dllonexit`, `__getmainargs`, `__iob_func`, `__libm_sse2_acos`, `__libm_sse2_acosf`, `__libm_sse2_asin`, `__libm_sse2_asinf`, `__libm_sse2_atan2`, `__libm_sse2_atanf`, `__libm_sse2_cos`, `__libm_sse2_cosf`, `__libm_sse2_expf`, `__libm_sse2_log`, `__libm_sse2_log10f`, `__libm_sse2_logf`, `__libm_sse2_pow`, `__libm_sse2_powf`, `__libm_sse2_sin`, `__libm_sse2_sinf`, `__libm_sse2_tan`, `__libm_sse2_tanf`, `__set_app_type`, `__setusermatherr`, `_acmdln`, `_amsg_exit`, `_cexit`, `_CIacos`, `_CIasin`, `_CIatan`, `_CIatan2`, `_CIcos`, `_CIexp`, `_CIfmod`, `_CIlog`, `_CIlog10`, `_CIpow`, `_CIsin`, `_CIsqrt`, `_CItan`, `_commode`, `_configthreadlocale`, `_controlfp_s`, `_crt_debugger_hook`, `_CxxThrowException`, `_difftime64`, `_errno`, `_except_handler3`, `_exit`, `_finite`, `_fmode`, `_fpclass`, `_gmtime64_s`, `_i64toa`, `_invoke_watson`, `_ismbblead`, `_isnan`, `_itoa_s`, `_lock`, `_onexit`, `_set_abort_behavior`, `_set_invalid_parameter_handler`, `_set_purecall_handler`, `_set_SSE2_enable`, `_snprintf`, `_strdup`, `_stricmp`, `_strtoi64`, `_strtoui64`, `_time64`, `_unlock`, `_vsnprintf`, `_vsnprintf_s`, `_vsnwprintf`, `_vsnwprintf_s`, `_vswprintf`, `_vswprintf_c_l`, `_wcsicmp`, `_wcsicoll`, `_wcsnicmp`, `_wcstoui64`, `_wfopen`, `_wfopen_s`, `_wmkdir`, `_wstat64`, `_wstrdate_s`, `_wstrtime_s`, `_wtof`, `_wtoi`, `_wtoi64`, `_XcptFilter`, `abort`, `atof`, `atoi`, `ceil`, `cos`, `except_handler4_common`, `exit`, `fclose`, `feof`, `fflush`, `fgets`, `floor`, `fopen`, `fprintf`, `fread`, `free`, `frexp`, `fseek`, `ftell`, `ftime64`, `fwrite`, `initterm`, `initterm_e`, `isdigit`, `isspace`, `iswpunct`, `isxdigit`, `ldexp`, `localeconv`, `longjmp`, `malloc`, `memcmp`, `memcpy`, `memmove`, `memset`, `printf`, `purecall`, `qsort`, `rand`, `realloc`, `rewind`, `set_terminate`, `setjmp3`, `sin`, `sprintf`, `sprintf_s`, `srand`, `stat64i32`, `strcat_s`, `strchr`, `strcpy_s`, `strcspn`, `strncat`, `strncmp`, `strncpy`, `strncpy_s`, `strrchr`, `strspn`, `strstr`, `strtod`, `strtol`, `strtoul`, `swprintf_s`, `swscanf_s`, `terminate`, `tolower`, `vswprintf_s`, `wcscat_s`, `wcschr`, `wcscoll`, `wcscpy_s`, `wcsncat_s`, `wcsncmp`, `wcsncpy`, `wcsncpy_s`, `wcsnlen`, `wcsrchr`, `wcsstr`, `wcstod`, `wcstoul`, `wprintf`, `wutime64`

### OLE32.DLL (11)

`CoCreateGuid`, `CoCreateInstance`, `CoFreeUnusedLibraries`, `CoInitialize`, `CoInitializeEx`, `CoSetProxyBlanket`, `CoTaskMemAlloc`, `CoTaskMemFree`, `CoUninitialize`, `CreateStreamOnHGlobal`, `StringFromGUID2`

### OLEAUT32.DLL (2)

`Ordinal_2`, `Ordinal_6`

### PHYSXEXTENSIONS.DLL (1)

`NxCreateExtension`

### PHYSXLOADER.DLL (6)

`NxCreatePhysicsSDK`, `NxGetCookingLib`, `NxGetPhysicsSDK`, `NxGetPhysicsSDKAllocator`, `NxGetUtilLib`, `NxReleasePhysicsSDK`

### POWRPROF.DLL (1)

`CallNtPowerInformation`

### PSAPI.DLL (1)

`GetProcessMemoryInfo`

### SHELL32.DLL (3)

`CommandLineToArgvW`, `ShellExecuteW`, `SHGetFolderPathW`

### STEAM_API.DLL (20)

`SteamAPI_Init`, `SteamAPI_RegisterCallback`, `SteamAPI_RegisterCallResult`, `SteamAPI_RunCallbacks`, `SteamAPI_SetMiniDumpComment`, `SteamAPI_Shutdown`, `SteamAPI_UnregisterCallback`, `SteamAPI_UnregisterCallResult`, `SteamAPI_WriteMiniDump`, `SteamApps`, `SteamFriends`, `SteamGameServer`, `SteamGameServer_Shutdown`, `SteamMatchmaking`, `SteamNetworking`, `SteamRemoteStorage`, `SteamScreenshots`, `SteamUser`, `SteamUserStats`, `SteamUtils`

### USER32.DLL (85)

`AdjustWindowRect`, `BeginPaint`, `CallNextHookEx`, `CallWindowProcW`, `ClientToScreen`, `ClipCursor`, `CloseClipboard`, `CreateWindowExW`, `DefWindowProcW`, `DestroyWindow`, `DialogBoxParamW`, `DispatchMessageW`, `DrawStateW`, `DrawTextExW`, `EmptyClipboard`, `EndDialog`, `EndPaint`, `FillRect`, `FrameRect`, `GetActiveWindow`, `GetAsyncKeyState`, `GetCapture`, `GetClientRect`, `GetClipboardData`, `GetClipCursor`, `GetCursorInfo`, `GetCursorPos`, `GetDlgItem`, `GetFocus`, `GetForegroundWindow`, `GetKeyboardLayout`, `GetKeyState`, `GetMessageW`, `GetMonitorInfoW`, `GetSystemMetrics`, `GetTopWindow`, `GetWindowLongW`, `GetWindowPlacement`, `GetWindowRect`, `GetWindowThreadProcessId`, `InvalidateRect`, `InvertRect`, `IsIconic`, `LoadCursorW`, `LoadIconW`, `LoadImageW`, `MapWindowPoints`, `MessageBoxW`, `MonitorFromWindow`, `OpenClipboard`, `PeekMessageW`, `PostMessageW`, `PostQuitMessage`, `PostThreadMessageW`, `RegisterClassExW`, `RegisterClassW`, `RegisterDeviceNotificationW`, `RegisterHotKey`, `ReleaseCapture`, `ScreenToClient`, `SendInput`, `SetActiveWindow`, `SetCapture`, `SetClipboardData`, `SetCursor`, `SetCursorPos`, `SetDlgItemTextW`, `SetFocus`, `SetForegroundWindow`, `SetRect`, `SetRectEmpty`, `SetWindowLongW`, `SetWindowPlacement`, `SetWindowPos`, `SetWindowsHookExW`, `SetWindowTextW`, `ShowCursor`, `ShowWindow`, `SystemParametersInfoW`, `TranslateMessage`, `UnhookWindowsHookEx`, `UnregisterClassW`, `UnregisterDeviceNotification`, `UnregisterHotKey`, `UpdateWindow`

### WINHTTP.DLL (13)

`WinHttpCloseHandle`, `WinHttpConnect`, `WinHttpCrackUrl`, `WinHttpOpen`, `WinHttpOpenRequest`, `WinHttpQueryDataAvailable`, `WinHttpQueryHeaders`, `WinHttpReadData`, `WinHttpReceiveResponse`, `WinHttpSendRequest`, `WinHttpSetStatusCallback`, `WinHttpSetTimeouts`, `WinHttpWriteData`

### WININET.DLL (10)

`HttpOpenRequestW`, `HttpSendRequestW`, `InternetCloseHandle`, `InternetConnectW`, `InternetCrackUrlW`, `InternetOpenW`, `InternetQueryOptionW`, `InternetReadFile`, `InternetSetOptionW`, `InternetSetStatusCallbackW`

### WINMM.DLL (2)

`timeBeginPeriod`, `timeGetTime`

### WSOCK32.DLL (25)

`Ordinal_1`, `Ordinal_10`, `Ordinal_111`, `Ordinal_115`, `Ordinal_116`, `Ordinal_12`, `Ordinal_13`, `Ordinal_14`, `Ordinal_15`, `Ordinal_16`, `Ordinal_17`, `Ordinal_18`, `Ordinal_19`, `Ordinal_2`, `Ordinal_20`, `Ordinal_21`, `Ordinal_23`, `Ordinal_3`, `Ordinal_4`, `Ordinal_52`, `Ordinal_57`, `Ordinal_6`, `Ordinal_7`, `Ordinal_8`, `Ordinal_9`

### X3DAUDIO1_7.DLL (2)

`X3DAudioCalculate`, `X3DAudioInitialize`

### XAPOFX1_5.DLL (1)

`CreateFX`

### XINPUT1_3.DLL (2)

`Ordinal_2`, `Ordinal_3`
