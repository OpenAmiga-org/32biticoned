
objects = main.o editor.o gui.o project.o paint.o brush.o file.o

iconed : $(objects)
	gcc $(objects) -lauto -o iconed

main.o : main.c editor.h gui.h project.h
	gcc main.c -c

editor.o : editor.c editor.h gui.h project.h
	gcc editor.c -c

gui.o : gui.c editor.h gui.h
	gcc gui.c -c

project.o : project.c editor.h gui.h project.h
	gcc project.c -c

paint.o : paint.c editor.h gui.h project.h
	gcc paint.c -c

brush.o : brush.c brush.h editor.h gui.h project.h
	gcc brush.c -c

file.o : file.c
	gcc file.c -c
