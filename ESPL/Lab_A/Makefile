#format is target-name: target dependencies 

 

#{-tab-}actions 

 # All Targets 

all: labA 

 # Tool invocations 

# Executable "labA" depends on the files numbers.o , add.o and main.o. 

labA: numbers.o main.o add.o

	gcc -m32 -g -Wall -o labA numbers.o main.o add.o

 # Depends on the source and header files 

numbers.o: numbers.c

	gcc -g -Wall -m32 -c -o numbers.o numbers.c 

main.o: main.c

	gcc -g -Wall -m32 -c -o main.o main.c 

add.o: add.s

	nasm -g -f elf -w+all -o add.o add.s

 #tell make that "clean" is not a file name! 

.PHONY: clean 

 #Clean the build directory 

clean:

	rm -f *.o labA 

