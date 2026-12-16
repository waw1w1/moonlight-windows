# Use alongside the generated app/Makefile.Debug in a Linux debug build.
.PHONY: check-render
check-render:
	$(CXX) $(CXXFLAGS) $(INCPATH) -fno-access-control -c $(SUITE)/render.cpp -o $(TEMP_BUILD)/render.o
	$(LINK) $(LFLAGS) -o $(TEMP_BUILD)/render $(TEMP_BUILD)/render.o \
	    $(filter-out debug/main.o,$(OBJECTS)) $(OBJCOMP) $(LIBS) \
	    -Wl,--wrap=SDL_UpdateYUVTexture -Wl,--wrap=SDL_RenderPresent
	HOME=$(TEMP_BUILD) QT_QPA_PLATFORM=offscreen SDL_VIDEODRIVER=dummy $(TEMP_BUILD)/render
