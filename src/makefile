CXXFLAGS = -O2
objects = gui.o main.o project.o paint.o file.o config.o effects.o effectswin.o transformwin.o tools.o layers.o workspace.o explorer.o projectexplorer.o transpwin.o newfrompic.o build.o thumbs.o icondata.o settingswin.o symbols.o batch.o text.o textwin.o flood.o gradient.o shapes.o pens.o retouch.o select.o mirror.o

# FreeType (in the SDK's local libraries) draws the text layers; its
# headers are in freetype2/ beside the SDK's other local headers (where
# the compiler finds them: an absolute path; else the usual place).
FTINC := $(shell printf '\043include <freetype2/ft2build.h>\n' | $(CXX) -xc++ -M -MG - 2>/dev/null | tr ' ' '\n' | grep "^/.*/ft2build.h$$" | sed "s,/ft2build.h,,")
ifeq ($(FTINC),)
FTINC := /SDK/local/common/include/freetype2
endif

iconed : $(objects)
	$(CXX) $(objects) -lfreetype -lpng -lz -lauto -lraauto -athread=single -o iconed

text.o : text.cpp text.h
	$(CXX) text.cpp -c $(CXXFLAGS) -I$(FTINC)

textwin.o : textwin.cpp gui.h pens.h retouch.h select.h project.h effects.h text.h workspace.h
	$(CXX) textwin.cpp -c $(CXXFLAGS)

gui.o : gui.cpp gui.h pens.h retouch.h select.h config.h project.h text.h effects.h
	$(CXX) gui.cpp -c $(CXXFLAGS)

main.o : main.cpp gui.h pens.h retouch.h select.h config.h project.h text.h effects.h
	$(CXX) main.cpp -c $(CXXFLAGS)

project.o : project.cpp project.h text.h effects.h
	$(CXX) project.cpp -c $(CXXFLAGS)

paint.o : paint.cpp gui.h pens.h retouch.h select.h project.h text.h effects.h
	$(CXX) paint.cpp -c $(CXXFLAGS)

file.o : file.cpp
	$(CXX) file.cpp -c $(CXXFLAGS)

config.o : config.cpp gui.h pens.h retouch.h select.h config.h project.h text.h effects.h
	$(CXX) config.cpp -c $(CXXFLAGS)

effects.o : effects.cpp effects.h
	$(CXX) effects.cpp -c $(CXXFLAGS)

effectswin.o : effectswin.cpp effects.h fxwin.h gui.h pens.h retouch.h select.h project.h text.h
	$(CXX) effectswin.cpp -c $(CXXFLAGS)

transformwin.o : transformwin.cpp effects.h fxwin.h gui.h pens.h retouch.h select.h project.h text.h workspace.h
	$(CXX) transformwin.cpp -c $(CXXFLAGS)

flood.o : flood.cpp flood.h
	$(CXX) flood.cpp -c $(CXXFLAGS)

shapes.o : shapes.cpp shapes.h
	$(CXX) shapes.cpp -c $(CXXFLAGS)
pens.o : pens.cpp pens.h
	$(CXX) pens.cpp -c $(CXXFLAGS)
mirror.o : mirror.cpp mirror.h
	$(CXX) mirror.cpp -c $(CXXFLAGS)
select.o : select.cpp select.h
	$(CXX) select.cpp -c $(CXXFLAGS)
retouch.o : retouch.cpp retouch.h select.h
	$(CXX) retouch.cpp -c $(CXXFLAGS)

gradient.o : gradient.cpp gradient.h
	$(CXX) gradient.cpp -c $(CXXFLAGS)

tools.o : tools.cpp gui.h pens.h retouch.h select.h project.h text.h effects.h flood.h gradient.h shapes.h mirror.h
	$(CXX) tools.cpp -c $(CXXFLAGS)

layers.o : layers.cpp gui.h pens.h retouch.h select.h project.h text.h effects.h
	$(CXX) layers.cpp -c $(CXXFLAGS)

workspace.o : workspace.cpp gui.h pens.h retouch.h select.h config.h project.h text.h workspace.h effects.h
	$(CXX) workspace.cpp -c $(CXXFLAGS)

explorer.o : explorer.cpp gui.h pens.h retouch.h select.h config.h project.h text.h workspace.h projectexplorer.h effects.h
	$(CXX) explorer.cpp -c $(CXXFLAGS)

icondata.o : icondata.cpp gui.h pens.h retouch.h select.h project.h text.h workspace.h effects.h
	$(CXX) icondata.cpp -c $(CXXFLAGS)

# The project explorer gadget: an identical copy of projectexplorer.c/.h
# from https://github.com/OpenAmiga-org/ProjectExplorerGadget (C, built
# here as C++).
projectexplorer.o : projectexplorer.c projectexplorer.h
	$(CXX) -x c++ projectexplorer.c -c $(CXXFLAGS)

# The effects timing (step 3a of the live effects plan, done); not part of the release.
# Tests of the live effect settings; runs on any machine:
#   g++ fxtest.cpp effects.cpp -lm -o fxtest && ./fxtest
#   g++ texttest.cpp text.cpp $(pkg-config --cflags --libs freetype2) -o texttest && ./texttest
fxtest : fxtest.cpp effects.cpp effects.h
	$(CXX) fxtest.cpp effects.cpp -lm -o fxtest

# Tests of the Fill tool; runs on any machine.
floodtest : floodtest.cpp flood.cpp flood.h
	$(CXX) floodtest.cpp flood.cpp -o floodtest

# Tests of the Gradient tool; runs on any machine.
gradtest : gradtest.cpp gradient.cpp gradient.h
	$(CXX) gradtest.cpp gradient.cpp -lm -o gradtest

# Tests of the rounded rectangles and the filled polygon; runs on any machine.
shapetest : shapetest.cpp shapes.cpp shapes.h
	$(CXX) shapetest.cpp shapes.cpp -lm -o shapetest
selecttest : selecttest.cpp select.cpp select.h shapes.cpp shapes.h
	$(CXX) selecttest.cpp select.cpp shapes.cpp -lm -o selecttest
retouchtest : retouchtest.cpp retouch.cpp retouch.h select.h
	$(CXX) retouchtest.cpp retouch.cpp -lm -o retouchtest
mirrortest : mirrortest.cpp mirror.cpp mirror.h retouch.cpp retouch.h select.cpp select.h
	$(CXX) -O2 -Wall mirrortest.cpp mirror.cpp retouch.cpp select.cpp -o mirrortest
pentest : pentest.cpp pens.cpp pens.h shapes.cpp shapes.h
	$(CXX) pentest.cpp pens.cpp shapes.cpp -lm -o pentest

fxtime : fxtime.o effects.o
	$(CXX) fxtime.o effects.o -lm -o fxtime

fxtime.o : fxtime.cpp effects.h
	$(CXX) fxtime.cpp -c $(CXXFLAGS)

transpwin.o : transpwin.cpp gui.h pens.h retouch.h select.h project.h text.h workspace.h effects.h
	$(CXX) transpwin.cpp -c $(CXXFLAGS)

newfrompic.o : newfrompic.cpp gui.h pens.h retouch.h select.h project.h text.h effects.h workspace.h
	$(CXX) newfrompic.cpp -c $(CXXFLAGS)

batch.o : batch.cpp gui.h pens.h retouch.h select.h project.h text.h workspace.h effects.h
	$(CXX) batch.cpp -c $(CXXFLAGS)

build.o : build.cpp gui.h pens.h retouch.h select.h project.h text.h workspace.h effects.h
	$(CXX) build.cpp -c $(CXXFLAGS)

thumbs.o : thumbs.cpp gui.h pens.h retouch.h select.h project.h text.h effects.h workspace.h symbols.h
	$(CXX) thumbs.cpp -c $(CXXFLAGS)

symbols.o : symbols.cpp symbols.h
	$(CXX) symbols.cpp -c $(CXXFLAGS)

settingswin.o : settingswin.cpp gui.h pens.h retouch.h select.h config.h workspace.h project.h text.h effects.h
	$(CXX) settingswin.cpp -c $(CXXFLAGS)
