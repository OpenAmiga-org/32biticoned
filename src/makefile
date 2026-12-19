CXXFLAGS = -O2
objects = gui.o main.o project.o paint.o file.o config.o effects.o effectswin.o transformwin.o tools.o layers.o workspace.o explorer.o treegadget.o transpwin.o newfrompic.o build.o thumbs.o icondata.o settingswin.o symbols.o batch.o

iconed : $(objects)
	$(CXX) $(objects) -lauto -lraauto -athread=single -o iconed

gui.o : gui.cpp gui.h config.h project.h
	$(CXX) gui.cpp -c $(CXXFLAGS)

main.o : main.cpp gui.h config.h project.h
	$(CXX) main.cpp -c $(CXXFLAGS)

project.o : project.cpp project.h
	$(CXX) project.cpp -c $(CXXFLAGS)

paint.o : paint.cpp gui.h project.h
	$(CXX) paint.cpp -c $(CXXFLAGS)

file.o : file.cpp
	$(CXX) file.cpp -c $(CXXFLAGS)

config.o : config.cpp gui.h config.h
	$(CXX) config.cpp -c $(CXXFLAGS)

effects.o : effects.cpp effects.h
	$(CXX) effects.cpp -c $(CXXFLAGS)

effectswin.o : effectswin.cpp effects.h fxwin.h gui.h project.h
	$(CXX) effectswin.cpp -c $(CXXFLAGS)

transformwin.o : transformwin.cpp effects.h fxwin.h gui.h project.h
	$(CXX) transformwin.cpp -c $(CXXFLAGS)

tools.o : tools.cpp gui.h project.h
	$(CXX) tools.cpp -c $(CXXFLAGS)

layers.o : layers.cpp gui.h project.h
	$(CXX) layers.cpp -c $(CXXFLAGS)

workspace.o : workspace.cpp gui.h config.h project.h workspace.h
	$(CXX) workspace.cpp -c $(CXXFLAGS)

explorer.o : explorer.cpp gui.h config.h project.h workspace.h treegadget.h
	$(CXX) explorer.cpp -c $(CXXFLAGS)

icondata.o : icondata.cpp gui.h project.h workspace.h
	$(CXX) icondata.cpp -c $(CXXFLAGS)

treegadget.o : treegadget.cpp treegadget.h
	$(CXX) treegadget.cpp -c $(CXXFLAGS)

# A test of the tree gadget on its own; not part of the release.
treetest : treetest.o treegadget.o
	$(CXX) treetest.o treegadget.o -lauto -lraauto -athread=single -o treetest

treetest.o : treetest.cpp treegadget.h
	$(CXX) treetest.cpp -c $(CXXFLAGS)

# The effects timing (docs/realtime-effects.md, 3a); not part of the release.
# Tests of the live effect settings; runs on any machine:
#   g++ fxtest.cpp effects.cpp -lm -o fxtest && ./fxtest
fxtest : fxtest.cpp effects.cpp effects.h
	$(CXX) fxtest.cpp effects.cpp -lm -o fxtest

fxtime : fxtime.o effects.o
	$(CXX) fxtime.o effects.o -lm -o fxtime

fxtime.o : fxtime.cpp effects.h
	$(CXX) fxtime.cpp -c $(CXXFLAGS)

transpwin.o : transpwin.cpp gui.h project.h workspace.h
	$(CXX) transpwin.cpp -c $(CXXFLAGS)

newfrompic.o : newfrompic.cpp gui.h project.h effects.h workspace.h
	$(CXX) newfrompic.cpp -c $(CXXFLAGS)

batch.o : batch.cpp gui.h project.h workspace.h
	$(CXX) batch.cpp -c $(CXXFLAGS)

build.o : build.cpp gui.h project.h workspace.h
	$(CXX) build.cpp -c $(CXXFLAGS)

thumbs.o : thumbs.cpp gui.h project.h effects.h workspace.h symbols.h
	$(CXX) thumbs.cpp -c $(CXXFLAGS)

symbols.o : symbols.cpp symbols.h
	$(CXX) symbols.cpp -c $(CXXFLAGS)

settingswin.o : settingswin.cpp gui.h config.h workspace.h
	$(CXX) settingswin.cpp -c $(CXXFLAGS)
