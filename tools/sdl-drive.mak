# Build from a private sibling of .local/build so ROOT matches the reference makefile.
!INCLUDE ..\..\Makefile
DRIVEOBJS = $(CPPOBJS:king_app.obj=king_app-drive.obj) game_drive_win.obj sdl_window.obj
DRIVEFLAGS = $(CFLAGS) /I"$(SDL3SDK)\include" /DHT2_SDL_DRIVE $(FIXTUREFLAG)

!IFDEF FIXTUREFLAG
DRIVE_FIXTURE = $(ROOT)\tests\sdl-drive\virtual_drive.inc
!ENDIF

sdl-game: resources king-drive.exe
	copy /Y "$(SDL3SDK)\lib\x86\SDL3.dll" SDL3.dll >nul

king_app-drive.obj: $(ROOT)\src\truck\king_app.cpp $(ROOT)\src\common\king.h
	$(CC) $(DRIVEFLAGS) /Fo$@ $(ROOT)\src\truck\king_app.cpp

game_drive_win.obj: $(ROOT)\src\platform\game_drive_win.cpp $(ROOT)\src\platform\sdl_window.h $(ROOT)\src\common\king.h $(DRIVE_FIXTURE)
	$(CC) $(DRIVEFLAGS) /Fo$@ $(ROOT)\src\platform\game_drive_win.cpp

sdl_window.obj: $(ROOT)\src\platform\sdl_window.cpp $(ROOT)\src\platform\sdl_window.h
	$(CC) $(DRIVEFLAGS) /Fo$@ $(ROOT)\src\platform\sdl_window.cpp

king-drive.exe: $(DRIVEOBJS) $(RES) dinput-import.lib ini-decimal.lib "$(SDL3SDK)\lib\x86\SDL3.lib"
	$(LINK) /nologo $(DRIVEOBJS) $(RES) /SUBSYSTEM:WINDOWS,5.01 /MACHINE:X86 $(LIBPATH_FLAGS) $(LIBS) $(CRTLIBS) "$(SDL3SDK)\lib\x86\SDL3.lib" /FIXED /ENTRY:WinMainCRTStartup /RELEASE /INCREMENTAL:NO /DEBUG:NONE /NXCOMPAT:NO /TSAWARE:NO /OUT:$@ /MAP:king-drive.map

sdl-clean: distclean
	-del /q king-drive.exe king-drive.map king_app-drive.obj game_drive_win.obj sdl_window.obj SDL3.dll 2>nul

!IFDEF VULKAN_ROAD
renderer.obj: $(ROOT)\src\engine\renderer.cpp $(ROOT)\src\engine\vulkan_road_draw.h $(ROOT)\src\common\vulkan_road_abi.h
	$(CC) $(CFLAGS) /DHT2_VULKAN_ROAD /Fo$@ $(ROOT)\src\engine\renderer.cpp

effects.obj: $(ROOT)\src\truck\effects.cpp $(ROOT)\src\common\vulkan_road_abi.h
	$(CC) $(CFLAGS) /DHT2_VULKAN_ROAD /Fo$@ $(ROOT)\src\truck\effects.cpp
!ENDIF
