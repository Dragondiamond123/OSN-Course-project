# LangOS Distributed File System

## Project Overview

A distributed document collaboration system with multiple concurrent clients, a centralized Name Server, and multiple Storage Servers supporting real-time file operations with sentence-level locking.

## Team: Lannisters

## Architecture

```
┌─────────┐     ┌─────────┐     ┌─────────┐
│ Client 1│     │ Client 2│     │ Client N│
└────┬────┘     └────┬────┘     └────┬────┘
     │               │               │
     └───────────┬───┴───────────────┘
                 │
          ┌──────▼──────┐
          │ Name Server │ (Central Coordinator)
          └──────┬──────┘
                 │
     ┌───────────┼───────────┐
     │           │           │
┌────▼────┐ ┌───▼────┐ ┌───▼────┐
│Storage  │ │Storage │ │Storage │
│Server 1 │ │Server 2│ │Server N│
└─────────┘ └────────┘ └────────┘
```

## Features Implemented

### Core User Functionalities (150 marks)
- ✅ VIEW - List files with flags (-a, -l, -al)
- ✅ READ - Display file content
- ✅ CREATE - Create new files
- ✅ WRITE - Edit files with sentence-level locking
- ✅ UNDO - Revert last change
- ✅ INFO - File metadata
- ✅ DELETE - Remove files
- ✅ STREAM - Word-by-word streaming (0.1s delay)
- ✅ LIST - List all users
- ✅ ADDACCESS/REMACCESS - Access control
- ✅ EXEC - Execute file as shell commands

### System Requirements (40 marks)
- ✅ Data Persistence - Files stored on disk
- ✅ Access Control - Owner-based permissions
- ✅ Logging - Comprehensive logging to files
- ✅ Error Handling - Complete error code system
- ✅ Efficient Search - Trie-based O(m) search with LRU cache

### Technical Implementation
- ✅ TCP Sockets for communication
- ✅ Multi-threading for concurrent connections
- ✅ Trie data structure for efficient file indexing
- ✅ LRU Cache for search optimization
- ✅ Sentence-level locking for collaborative editing
- ✅ File-level undo mechanism

## Build Instructions

### Prerequisites
- GCC compiler
- POSIX-compliant system (Linux/Unix)
- Make utility

### Compilation

```bash
# Build all components
make

# Build specific components
make bin/name_server
make bin/storage_server
make bin/client

# Clean build
make clean

# Complete cleanup (including logs)
make distclean
```

## Running the System

### 1. Start Name Server

```bash
./bin/name_server <port>

# Example:
./bin/name_server 8080
```

### 2. Start Storage Server(s)

You can start multiple storage servers on different ports:

```bash
./bin/storage_server <nm_ip> <nm_port> <client_port> <storage_path>

# Example 1:
./bin/storage_server 127.0.0.1 8080 8081 ./storage/ss1

# Example 2 (second storage server):
./bin/storage_server 127.0.0.1 8080 8082 ./storage/ss2
```

### 3. Start Client(s)

Multiple clients can connect simultaneously:

```bash
./bin/client <nm_ip> <nm_port>

# Example:
./bin/client 127.0.0.1 8080
```

## Usage Examples

### CREATE a file
```
user1> CREATE myfile.txt
File Created Successfully!
```

### VIEW files
```
user1> VIEW
--> myfile.txt
--> document.txt

user1> VIEW -l
-------------------------------------------------------------
|  Filename  | Words | Chars | Last Access Time | Owner |
|------------|-------|-------|------------------|-------|
| myfile.txt |   10  |   52  | 2025-10-23 14:32 | user1 |
-------------------------------------------------------------
```

### WRITE to file
```
user1> WRITE myfile.txt 0
Sentence locked. Enter updates (format: <word_index> <content>):
Type ETIRW when done.
> 1 Hello world.
> 3 This is amazing!
> ETIRW
Write Successful!
```

### READ file
```
user1> READ myfile.txt
Hello world. This is amazing!
```

### STREAM file
```
user1> STREAM myfile.txt
Hello world. This is amazing!
(Each word appears with 0.1s delay)
```

### UNDO changes
```
user1> UNDO myfile.txt
Undo Successful!
```

### Access Control
```
user1> ADDACCESS -R myfile.txt user2
Access granted successfully!

user1> ADDACCESS -W myfile.txt user2
Access granted successfully!

user1> REMACCESS myfile.txt user2
Access removed successfully!
```

### INFO
```
user1> INFO myfile.txt
--> File: myfile.txt
--> Owner: user1
--> Created: 2025-10-23 14:21
--> Last Modified: 2025-10-23 14:32
--> Size: 52 bytes
--> Access: user1 (RW), user2 (R)
--> Last Accessed: 2025-10-23 14:32 by user1
```

### EXEC
```
user1> EXEC commands.txt
(Executes each line as shell command and displays output)
```

## Directory Structure

```
course-project-lannisters/
├── README.md                 # This file
├── PROJECT_ANALYSIS.md       # Detailed project analysis
├── Makefile                  # Build system
├── include/                  # Header files
│   ├── common.h              # Common definitions
│   ├── protocol.h            # Message protocol
│   ├── trie.h                # Trie data structure
│   ├── cache.h               # LRU cache
│   └── file_manager.h        # File operations
├── src/                      # Source files
│   ├── name_server.c         # Name Server implementation
│   ├── storage_server.c      # Storage Server implementation
│   ├── client.c              # Client implementation
│   ├── utils.c               # Utility functions
│   ├── protocol.c            # Protocol implementation
│   ├── trie.c                # Trie implementation
│   ├── cache.c               # Cache implementation
│   └── file_manager.c        # File manager implementation
├── bin/                      # Compiled binaries (generated)
├── obj/                      # Object files (generated)
├── logs/                     # Log files (generated)
├── storage/                  # Storage server data (generated)
└── metadata/                 # Metadata storage (generated)
```

## Error Handling

The system uses a comprehensive error code system:

- `ERR_FILE_NOT_FOUND` - File does not exist
- `ERR_NO_READ_ACCESS` - User lacks read permission
- `ERR_NO_WRITE_ACCESS` - User lacks write permission
- `ERR_FILE_EXISTS` - File already exists
- `ERR_INVALID_INDEX` - Invalid sentence/word index
- `ERR_SENTENCE_LOCKED` - Sentence locked by another user
- `ERR_NOT_OWNER` - Operation requires ownership
- `ERR_SS_UNAVAILABLE` - Storage server unavailable
- `ERR_NETWORK_ERROR` - Network communication error

## Logging

All components maintain detailed logs:

- **Name Server**: `logs/name_server.log`
- **Storage Server**: `logs/storage_server.log`

Logs include:
- Timestamps
- IP addresses and ports
- Usernames
- Operations performed
- Success/failure status

## Technical Details

### Efficient Search (O(m) complexity)
- **Trie**: Stores all filenames for O(m) search where m = filename length
- **LRU Cache**: Caches recent 100 searches for instant retrieval
- **Hash-based**: Cache uses hashing for O(1) average-case lookup

### Sentence-Level Locking
- Each sentence can be locked independently
- Multiple users can edit different sentences simultaneously
- Locks automatically released on ETIRW or disconnect

### Data Persistence
- Files stored in `storage/<ss_id>/` directories
- Metadata maintained by Name Server
- Survives server restarts

### Concurrent Access
- Multi-threaded architecture
- pthread-based synchronization
- Read-write locks for file access
- Mutexes for metadata protection

## Testing

### Test Scenario 1: Concurrent Writes
```bash
# Terminal 1
./bin/client 127.0.0.1 8080
user1> WRITE test.txt 0
> 1 First sentence.
> ETIRW

# Terminal 2 (simultaneously)
./bin/client 127.0.0.1 8080
user2> WRITE test.txt 1
> 1 Second sentence.
> ETIRW
```

### Test Scenario 2: Access Control
```bash
# User1 creates file and grants read access
user1> CREATE private.txt
user1> ADDACCESS -R private.txt user2

# User2 can read but not write
user2> READ private.txt  # Success
user2> WRITE private.txt 0  # Error: No write access
```

### Test Scenario 3: Sentence Splitting
```bash
user1> WRITE test.txt 0
> 1 Hello. World. Test.
> ETIRW
# Results in 3 sentences: ["Hello", "World", "Test"]
```

## Performance Characteristics

- **File Search**: O(m) where m = filename length (Trie)
- **Cached Search**: O(1) average case (LRU Cache)
- **File Read**: O(n) where n = file size
- **Sentence Lock**: O(1) with mutex
- **Connection Handling**: Concurrent via threads

## Known Limitations

1. Single Name Server (SPOF by design for MVP)
2. Single-level undo (only one operation)
3. No built-in replication (bonus feature)
4. Period delimiter may split words like "e.g."

## Future Enhancements (Bonus)

- Hierarchical folder structure
- Checkpoints for version control
- Request access mechanism
- Fault tolerance with replication
- Name Server redundancy

## Troubleshooting

### Port already in use
```bash
# Find process using port
lsof -i :<port>

# Kill process
kill -9 <pid>
```

### Connection refused
- Ensure Name Server is running first
- Check IP and port are correct
- Verify no firewall blocking

### Storage Server not registering
- Check Name Server is running
- Verify network connectivity
- Check logs for detailed errors

## Contributors

Team Lannisters
- Member 1: Name Server & Data Structures
- Member 2: Storage Server & File Management
- Member 3: Client & Protocol Implementation

## License

Academic Project - CS3 OSN Monsoon 2025

## References

- POSIX C Library Documentation
- TCP Socket Programming
- Stevens' Unix Network Programming
- CMU Distributed File Systems slides
