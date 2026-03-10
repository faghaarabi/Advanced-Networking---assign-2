# Remote Command Execution System (TCP Client–Server)
# Fereshteh Aghaarabi
# A01426237

## Overview

This project implements a **TCP-based remote command execution system** written in C.  
The system consists of two main components:

- **Server**
- **Client**

The client connects to the server and sends shell commands.  
The server executes the commands on the host machine and sends the output back to the client.

---

# Architecture

Client ---- TCP ----> Server


1. The **client** connects to the server using an IP address and port.
2. The client sends a command string.
3. The **server receives the command**.
4. The server executes the command using a child process.
5. The server sends back the **stdout and stderr output**.
6. The client displays the result.

---

# Features

- TCP socket communication
- Length-prefixed messaging protocol
- Process pool for handling multiple clients
- Command execution using `fork()` and `execve()`
- Output capture using pipes
- Support for redirection:
    - input `<`
    - output `>`
    - error `2>`
- Protection against dangerous shell characters

---

# File Structure

| File | Description |
|-----|-------------|
| `server.c` | Main server implementation and connection handling |
| `client.c` | Client program that sends commands to the server |
| `net_utils.c` | Networking helper functions |
| `net_utils.h` | Networking helper declarations |
| `shell_utils.c` | Command execution and redirection logic |
| `shell_utils.h` | Command execution interface |
| `CMakeLists.txt` | Build configuration |

---

# Message Protocol

Messages use a **length-prefixed format**: [4 byte length][message data]


Functions implementing the protocol:

- `send_msg()`
- `recv_msg()`
- `read_n()`
- `write_n()`

These ensure full message transmission even when TCP splits packets.

---

Logging
The system includes basic logging using the Unix syslog facility. Key events such as server startup, client connections, command execution, and errors are recorded for debugging and monitoring.
---

# Building the Project

The project uses **CMake**.

```bash
mkdir build
cd build
cmake ..
make

# Running the Server
./server <port> [pool_size]
./server 5555 4

# Running the Client
./client <server_ip> <port>

Example:

./client 127.0.0.1 5555


Process Model

The server creates a process pool using fork().

Parent
 ├── Worker 1
 ├── Worker 2
 ├── Worker 3
 └── Worker N
--- 

# Technologies Used

C programming language

POSIX sockets

fork / exec

pipes

Linux system calls

