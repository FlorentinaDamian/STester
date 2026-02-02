# Makefile pentru compilarea serverului & clientului TCP concurent

all:
	gcc server.c -I/usr/include/postgresql -lpq -lssl -lcrypto -o server
	gcc client.c -o client

clean:
	rm -f client server
