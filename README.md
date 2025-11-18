# LangOS Distributed File System

A fully-functional distributed file system supporting concurrent operations, access control, and real-time collaboration across multiple machines.

## 📋 Project Overview

LangOS is a distributed document collaboration system consisting of three main components:

- **Name Server (NS)**: Central coordinator managing file-to-storage-server mappings and client requests
- **Storage Server (SS)**: Handles file storage, retrieval, and concurrent access with sentence-level locking
- **Client**: User interface for file operations including create, read, write, delete, and execute

### Key Features

✅ **Word-Level Editing**: Edit files at word granularity with sentence-level locking  
✅ **Concurrent Access**: Multiple users can edit different sentences simultaneously  
✅ **Access Control**: File ownership with read/write permissions  
✅ **Command Execution**: Execute file contents as shell commands  
✅ **Real-Time Streaming**: Stream file content word-by-word  
✅ **Undo Support**: Revert last changes to files  
✅ **Data Persistence**: Files stored on disk survive server restarts  
✅ **Distributed Architecture**: Works across multiple machines on same network  
✅ **Efficient Search**: Trie-based file lookup with caching (O(k) complexity)  
✅ **Comprehensive Logging**: All operations logged with timestamps, IPs, and usernames

---

## 🚀 Quick Start

### Prerequisites

- GCC compiler
- POSIX-compliant system (Linux/Unix)
- pthread library
- Network connectivity (for distributed deployment)

### Build the Project

```bash
cd course-project-lannisters
make clean
make all
```

---

## 💻 Running on Same Laptop

### Terminal 1: Start Name Server
```bash
./bin/name_server 8080
```

### Terminal 2: Start Storage Server
```bash
./bin/storage_server 127.0.0.1 8080 8081 storage
```

### Terminal 3: Start Client
```bash
./bin/client 127.0.0.1 8080
```

**Enter username when prompted, then try commands:**
```
alice> CREATE test.txt
alice> WRITE test.txt 0
> 1 Hello world.
> ETIRW
alice> READ test.txt
alice> VIEW
alice> EXIT
```

---

## 🌐 Running Across Multiple Laptops

### Step 1: Find Server Laptop IP Address

On the laptop that will run Name Server:
```bash
hostname -I
# OR
ip addr show | grep "inet " | grep -v 127.0.0.1
```

Example output: `10.42.0.137`

### Step 2: On Server Laptop (10.42.0.137)

**Terminal 1: Name Server**
```bash
./bin/name_server 8080
```

**Terminal 2: Storage Server**
```bash
./bin/storage_server 10.42.0.137 8080 8081 storage
```

### Step 3: On Client Laptops (Other Machines)

**Copy the project to each client laptop and build:**
```bash
git clone <repository-url>
cd course-project-lannisters
make all
```

**Connect to Name Server:**
```bash
./bin/client 10.42.0.137 8080
```

### Step 4: Firewall Configuration (if needed)

On server laptop:
```bash
sudo ufw allow 8080/tcp  # Name Server
sudo ufw allow 8081/tcp  # Storage Server
sudo ufw status
```

### Step 5: Test Connection

From client laptop:
```bash
ping 10.42.0.137
nc -zv 10.42.0.137 8080  # Test Name Server port
```

---

## 📝 Available Commands

| Command | Description | Example |
|---------|-------------|---------|
| `CREATE` | Create a new file | `CREATE myfile.txt` |
| `READ` | Read file content | `READ myfile.txt` |
| `WRITE` | Edit file at word level | `WRITE myfile.txt 0` |
| `DELETE` | Delete a file (owner only) | `DELETE myfile.txt` |
| `VIEW` | List files | `VIEW`, `VIEW -a`, `VIEW -l`, `VIEW -al` |
| `INFO` | File metadata | `INFO myfile.txt` |
| `STREAM` | Stream content word-by-word | `STREAM myfile.txt` |
| `UNDO` | Revert last change | `UNDO myfile.txt` |
| `LIST` | List all users | `LIST` |
| `ADDACCESS` | Grant access | `ADDACCESS -R myfile.txt bob` |
| `REMACCESS` | Remove access | `REMACCESS myfile.txt bob` |
| `EXEC` | Execute file as commands | `EXEC script.txt` |
| `HELP` | Show help | `HELP` |
| `EXIT`/`QUIT` | Exit client | `EXIT` |

### WRITE Operation Example

```
alice> WRITE myfile.txt 0
Sentence locked. Enter updates (format: <word_index> <content>):
Type ETIRW when done.
> 1 Hello world.
> 2 This is a test.
> ETIRW
Write Successful!
```

**Word Index Semantics:**
- Position 1 = before first word
- Position 2 = after first word, before second word
- Position N = after word N-1

---

## 🏗️ Project Structure

```
course-project-lannisters/
├── bin/                    # Compiled binaries
├── obj/                    # Object files
├── src/                    # Source code
│   ├── name_server.c       # Name Server implementation
│   ├── storage_server.c    # Storage Server implementation
│   ├── client.c            # Client implementation
│   ├── file_manager.c      # File operations & locking
│   ├── protocol.c          # Network protocol
│   ├── trie.c              # Efficient file lookup
│   ├── cache.c             # Search caching
│   └── utils.c             # Utility functions
├── include/                # Header files
├── storage/                # File storage directory
├── logs/                   # System logs
├── metadata/               # File metadata (ownership, ACLs)
├── Makefile               # Build configuration
└── README.md              # This file
```

---

## 🔧 Implementation Highlights

### 1. Word-Level Editing with Sentence Locking
- Files parsed into sentences (delimited by `.`, `!`, `?`)
- Sentences parsed into words (space-separated)
- Lock acquired on specific sentence during WRITE
- Multiple users can edit different sentences simultaneously

### 2. Efficient File Lookup
- **Trie data structure** for O(k) filename lookup (k = filename length)
- **LRU cache** for recent searches
- Faster than linear O(n) search across all files

### 3. Access Control
- Owner automatically gets read/write access
- Fine-grained permissions: read-only or read-write
- Enforced at storage server level

### 4. Data Persistence
- All file operations immediately written to disk
- Files survive storage server restarts
- Metadata persisted in `metadata/files.db`

### 5. Distributed Architecture
- Automatic IP detection using `getsockname()`
- Support for multiple storage servers
- Clients connect through Name Server (single point of coordination)

### 6. Bug Fixes & Improvements
- ✅ Fixed WRITE operation word position semantics
- ✅ Fixed sentence delimiter handling in EXEC (cd .. now works)
- ✅ Fixed sentence parsing to skip whitespace after delimiters
- ✅ Fixed storage server disconnect handling with socket timeouts
- ✅ Implemented proper signal handlers (Ctrl+C exits cleanly)
- ✅ Added case-sensitive command validation

---

## 📊 Testing

### Run Comprehensive Tests
```bash
./comprehensive_test.sh
```

### Manual Testing Scenarios

**Test 1: Concurrent Editing**
- User A: `WRITE file.txt 0` → locks sentence 0
- User B: `WRITE file.txt 1` → locks sentence 1 (succeeds)
- User C: `WRITE file.txt 0` → waits (sentence 0 locked by User A)

**Test 2: Access Control**
- alice: `CREATE private.txt`
- bob: `READ private.txt` → Error (no access)
- alice: `ADDACCESS -R private.txt bob`
- bob: `READ private.txt` → Success

**Test 3: Distributed Operation**
- Name Server on Laptop A
- Storage Server on Laptop B
- Clients on Laptops C, D, E (all working simultaneously)

---

## 🐛 Known Issues & Solutions

### Issue: Storage server not visible from other laptops
**Solution:** Check firewall settings and ensure ports 8080/8081 are open

### Issue: "Connection refused" error
**Solution:** Verify Name Server is running and IP address is correct

### Issue: Files not persisting after restart
**Solution:** Storage server writes files to disk immediately; however, on restart, files need to be loaded from disk (currently in memory-only mode after restart)

---

## 📦 Deployment Scenarios

### Scenario 1: Single Machine Development
```bash
# All components on same machine
./bin/name_server 8080 &
./bin/storage_server 127.0.0.1 8080 8081 storage &
./bin/client 127.0.0.1 8080
```

### Scenario 2: Lab Environment (Multiple Storage Servers)
```bash
# Machine 1: Name Server
./bin/name_server 8080

# Machine 2: Storage Server 1
./bin/storage_server <ns-ip> 8080 8081 storage_ss1

# Machine 3: Storage Server 2
./bin/storage_server <ns-ip> 8080 8082 storage_ss2

# Machine 4+: Clients
./bin/client <ns-ip> 8080
```

### Scenario 3: Production-Like Setup
```bash
# Server machine (Name Server + Storage Server)
./bin/name_server 8080 &
./bin/storage_server <server-ip> 8080 8081 /var/langos/storage &

# Client machines (multiple users)
./bin/client <server-ip> 8080
```

---

## 🎓 What We Built

This project demonstrates:

1. **Distributed Systems Design**
   - Client-server architecture
   - Name Server as central coordinator
   - Storage Server for data management

2. **Concurrency Control**
   - Sentence-level locking using pthread
   - Reader-writer locks for file access
   - Thread-safe data structures

3. **Network Programming**
   - TCP socket communication
   - Custom message protocol
   - Timeout handling for disconnections

4. **Data Structures & Algorithms**
   - Trie for efficient filename lookup
   - LRU cache for search optimization
   - Linked lists for file management

5. **System Programming**
   - File I/O operations
   - Process management (fork, exec)
   - Signal handling (graceful shutdown)

6. **Real-World Features**
   - Access control and permissions
   - Undo/redo functionality
   - Command execution in sandboxed environment
   - Comprehensive error handling and logging

---

## 👥 Team

**Team Lannisters**

---

## 📄 License

This project is part of the Operating Systems and Networks (OSN) course assignment.

---

## 🙏 Acknowledgments

- Course instructors and TAs for project specifications
- POSIX documentation for threading and networking APIs
- Linux system programming resources

---

## 📞 Support

For issues or questions:
1. Check the `logs/` directory for error messages
2. Verify network connectivity between machines
3. Ensure firewall allows traffic on required ports
4. Review specification document for command syntax

**Happy Coding! 🚀**
