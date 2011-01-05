
objects = main.o editor.o gui.o project.o paint.o brush.o file.o

iconed : $(objects)
	gcc $(objects) -lauto -o iconed

main.o : main.c editor.h
	gcc main.c -c

editor.o : editor.c editor.h project.h gui.h brush.h
	gcc editor.c -c

gui.o : gui.c gui.h editor.h project.h brush.h
	gcc gui.c -c

project.o : project.c project.h
	gcc project.c -c

paint.o : paint.c editor.h brush.h gui.h
	gcc paint.c -c

brush.o : brush.c brush.h
	gcc brush.c -c

file.o : file.c
	gcc file.c -c
