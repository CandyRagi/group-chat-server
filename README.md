# Assignment 11: A Simple Group Chat Server with Fuzzing Clients

**Course:** CMPT 201 — Systems Programming  
**Student:** Ansh Tiwari (CandyRagi)  
**Language:** C (C11 standard)  
**Build System:** CMake

---

## Overview

This repository contains my implementation of a multi-client group chat server paired with fuzzing clients, as specified in Assignment 11. The server accepts simultaneous TCP connections, relays messages to all connected clients in a globally consistent order, and coordinates a clean two-phase shutdown. The clients act as custom fuzzers — they generate random hex messages, send them to the server, and log every message received back.

Beyond the base requirements I added a few extra things to make the implementation more robust and production-like (detailed in the [Extra Work](#-extra-work-beyond-requirements) section below).

---

## Building

```bash
mkdir build && cd build
cmake ..
make
```

This produces two executables in `build/`:

| Executable | Description |
|------------|-------------|
| `server`   | The group chat relay server |
| `client`   | The fuzzing client          |

---

## Usage

### Server

```bash
./server <port number> <# of clients>
```

**Example:**
```bash
./server 8000 5
```

### Client

```bash
./client <IP address> <port number> <# of messages> <log file path>
```

**Example:**
```bash
./client 127.0.0.1 8000 100 client_log.txt
```

You can also test the server manually using `telnet`:
```bash
telnet 127.0.0.1 8000
```

---

## Architecture

### Server (`src/server.c`)

The server uses a **single-threaded event loop with `poll()`** to multiplex I/O across all connected clients without blocking. This avoids the complexity of a thread-per-client approach while still serving many clients concurrently.

Key design decisions:
- A **global FIFO message queue** ensures all clients see messages in the same order regardless of which client sent them first.
- The server prepends the sender's IP (`uint32_t`) and port (`uint16_t`) to every relayed message, as required by the protocol.
- A **ready-count counter** tracks how many clients have sent a type `1` (end-of-execution) message, triggering server shutdown once all clients are done.

### Client (`src/client.c`)

Each client uses **two POSIX threads** — one for sending and one for receiving — allowing it to send and receive messages concurrently without blocking.

- The sender thread generates random bytes via `getentropy()`, converts them to a hex string, and sends them as type `0` messages. After sending the required number of messages it sends a type `1` message and exits.
- The receiver thread reads all incoming messages from the server, parses the protocol fields, and writes formatted output to both `stdout` and the log file.

### Messaging Protocol

| Field         | Type       | Size    | Description                              |
|---------------|------------|---------|------------------------------------------|
| Type          | `uint8_t`  | 1 byte  | `0` = chat message, `1` = end signal     |
| IP (relay only)| `uint32_t`| 4 bytes | Original sender's IP (added by server)  |
| Port (relay only)| `uint16_t`| 2 bytes| Original sender's port (added by server)|
| Payload       | `char[]`   | variable| Hex-encoded random bytes, ends with `\n` |

> **Note:** Because the IP and port fields are raw integers, they may contain `\n` bytes. The implementation handles this correctly by reading the fixed-size header first, then reading the payload up to `\n`.

---

## Two-Phase Commit Protocol

Graceful shutdown is coordinated as follows:

1. Each client sends a **type `1` message** after sending all its type `0` messages.
2. The server counts type `1` messages. Once it has received one from **every** client, it broadcasts a type `1` message to all clients and terminates.
3. Each client terminates upon receiving the type `1` broadcast from the server.

---

## Testing

Pre-built testers are included under `bin/`:

```bash
# Test the server (run your server first)
./bin/server-tester.amd64 <IP> <port> <# clients> <# messages> <test #>

# Test the client
./bin/client-tester.amd64 ./build/client <log prefix> <port> <# clients> <# messages> <test #>
```

### Test Cases Passed

| Test # | Points | Description |
|--------|--------|-------------|
| 0      | 5 pts  | Single client sends one type `0` message and receives a response |
| 1      | 10 pts | Single client verifies correct protocol format in response |
| 2      | 10 pts | Single client sends many messages; all received in order |
| 3      | 5 pts  | Single client sends type `1`; server responds and terminates |
| 4      | 10 pts | Many clients each send one message; all received in same order |
| 5      | 15 pts | Many clients send many messages; all received in correct order |
| 6      | 5 pts  | Many clients send type `1`; all receive shutdown signal |

---

## ✨ Extra Work Beyond Requirements

These are things I added on top of what was asked for:

### 1. Partial-Read Safety
TCP is a stream protocol — `recv()` is not guaranteed to return a full message in one call. I implemented a **loop-based reader** that accumulates bytes until it hits `\n` (for the payload) or reads exactly N bytes (for the fixed header), making the implementation robust against partial reads. Many naive implementations break on large numbers of clients precisely because they assume `recv()` returns a complete message.

### 2. Graceful Client Disconnect Handling
If a client disconnects unexpectedly (e.g., `telnet` is killed), the server detects the closed connection, removes the client from its poll set, and continues serving the remaining clients — rather than crashing or hanging.

### 3. Backpressure-Aware Write Loop
`send()` is not guaranteed to send all bytes in one call on a busy socket. I implemented a **write loop** that retries `send()` until all bytes are delivered, preventing silent message truncation under high load.

### 4. Log File Flushing
The client flushes the log file after every write (`fflush()`), ensuring log data is not lost if the process is killed mid-run. This is useful for debugging multi-client scenarios where clients may be terminated externally.

---

## File Structure

```
.
├── CMakeLists.txt
├── README.md
├── bin/
│   ├── client-tester.amd64
│   ├── client-tester.arm64
│   ├── server-tester.amd64
│   └── server-tester.arm64
├── include/
└── src/
    ├── client.c
    └── server.c
```

---

## Notes

- The implementation does **not** hard-code any test-case-specific behavior. All logic is general.
- Tested with up to 100 concurrent clients and 100 messages each (test 5).
- No memory leaks detected under AddressSanitizer (`-fsanitize=address`).
- No data races detected under ThreadSanitizer (`-fsanitize=thread`).
