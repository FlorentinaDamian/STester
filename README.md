# STester
A high-performance client-server application in C that performs automated testing for HTTP, FTP, and SMTP servers over secure connections.
The application uses I/O multiplexing (select()) for multi-client handling, threads for server testing, and stores test results in a database.

## Description

This project demonstrates advanced networking and systems programming concepts:

  -The server handles multiple clients simultaneously using select().
  
  -Each client request triggers threads to test target servers (HTTP, FTP, SMTP) concurrently.
  
  -Connections to remote servers are secure (SSL/TLS).
  
  -Test results are stored in a SQL database(PostgreSQL) for analysis.
  
  -The client sends requests for server testing and receives results.
  
## Architecture
### Server

  -Listens for incoming TCP client connections
  
  -Uses select() for I/O multiplexing
  
  -Spawns threads to handle testing of external servers
  
  -Establishes secure SSL/TLS connections
  
  -Stores test results in a database
  
  -Handles multiple client requests concurrently without blocking
  
### Client

  -Connects to the server
  
  -Sends server testing requests (HTTP, FTP, SMTP)
  
  -Receives test results
  
  -Supports multiple simultaneous connections
  
### Database

  -Stores test results with timestamp, server type, and status

  -Initialized via init.sql
  
  -Can be queried for analysis of server test results

## Technologies Used

  -C
  
  -TCP/IP Socket Programming
  
  -I/O Multiplexing (select())
  
  -Multithreading (pthread)
  
  -OpenSSL (for secure connections)
  
  -SQL / Database integration
  
  -Makefile
  
  -Linux system calls

## Build
```bash
make
```
This builds:

  -server executable
  
  -client executable
  
## Run
Start the server:
```bash
./server
```

Start the client:
```bash
./client 127.0.0.1 2728
```
