objects = gui.o main.o project.o paint.o file.o config.o

iconed : $(objects)
	g++ $(objects) -lauto -lraauto -o iconed

gui.o : gui.cpp gui.h config.h project.h
	g++ gui.cpp -c

main.o : main.cpp gui.h config.h project.h
	g++ main.cpp -c

project.o : project.cpp project.h
	g++ project.cpp -c

paint.o : paint.cpp gui.h project.h
	g++ paint.cpp -c

file.o : file.cpp
	g++ file.cpp -c

config.o : config.cpp gui.h config.h
	g++ config.cpp -c
