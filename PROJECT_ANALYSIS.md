# LangOS Distributed File System - Complete Project Analysis

## Project Overview
**Goal**: Build a distributed document collaboration system (like Google Docs) with a Christmas launch deadline  
**Total Marks**: 250 (200 core + 50 bonus)  
**Tech Stack**: C with POSIX libraries, TCP sockets  
**Team**: Lannisters

---

## 1. SYSTEM ARCHITECTURE

### 1.1 Core Components

#### **User Clients (Multiple Instances)**
- Interface for users to interact with the system
- Performs file operations: CREATE, READ, WRITE, DELETE, etc.
- Multiple clients run concurrently
- Each client identifies with a username for access control
- Can disconnect/reconnect anytime

#### **Name Server (Single Instance - Critical)**
- Central coordinator of the entire system
- Maps filenames to storage locations
- Routes client requests to appropriate Storage Servers
- Handles metadata management (access control, file info)
- Executes file commands (EXEC operation)
- **SPOF**: If Name Server fails, entire system goes down

#### **Storage Servers (Multiple Instances)**
- Physical storage of file data
- Handle file persistence and retrieval
- Support concurrent read/write access
- Manage sentence-level locking for writes
- Can disconnect/reconnect dynamically
- Must register with Name Server on startup

### 1.2 Communication Flow

```
Client → Name Server: All requests first go here
Name Server → Storage Server: For file operations
Client ↔ Storage Server: Direct connection for READ/WRITE/STREAM
```

---

## 2. FILE SYSTEM DESIGN

### 2.1 File Structure
- **Files**: Text-only, uniquely identified by name
- **Sentences**: Delimited by `.` `!` or `?`
- **Words**: ASCII characters separated by spaces
- **No size limits**: Must handle small and large files

### 2.2 Sentence-Level Locking
- Multiple users can view/edit a file simultaneously
- When a sentence is being edited, it's locked
- Other users cannot edit the same sentence until unlocked
- This enables collaborative editing without conflicts

---

## 3. USER FUNCTIONALITIES (150 Marks)

### **[10] VIEW - List Files**
```bash
VIEW         # User's accessible files
VIEW -a      # All system files
VIEW -l      # Detailed list (words, chars, timestamp, owner)
VIEW -al     # All files with details
```
**Implementation Notes:**
- Name Server handles this directly (no SS involvement)
- Filter based on access control list
- Must display: filename, word count, char count, last access time, owner

### **[10] READ - Display File Content**
```bash
READ <filename>
```
**Flow:**
1. Client → NM: Request with filename
2. NM → Client: Returns SS IP and port
3. Client → SS: Direct connection to fetch content
4. SS → Client: Sends entire file content
**Error Handling**: File not found, no read access

### **[10] CREATE - New File**
```bash
CREATE <filename>
```
**Flow:**
1. Client → NM: Create request
2. NM → SS: Forward create command
3. SS: Creates empty file, updates metadata
4. SS → NM: ACK
5. NM → Client: Success confirmation
**Error Handling**: File already exists

### **[30] WRITE - Edit File Content**
```bash
WRITE <filename> <sentence_number>
<word_index> <content>
<word_index> <content>
...
ETIRW  # Ends write session
```

**Critical Implementation Details:**
- Sentence indexing starts at 0
- Word indexing starts at 1
- Lock the sentence for entire WRITE session
- Multiple updates within one WRITE are atomic
- Sentence delimiters (`.`, `!`, `?`) create new sentences mid-content
- Update indices dynamically as sentences split
- Use swap files or locks to handle concurrent writes

**Edge Cases:**
- Index out of range (negative or > words+1)
- Sentence locked by another user
- No write access
- Sentence index updates after completion

**Example Flow:**
```
"Im just a mouse."  # Original sentence 0
WRITE <file> 0
4 deeply mistaken  # Insert at word 4
Result: "Im just a deeply mistaken mouse."
```

### **[15] UNDO - Revert Last Change**
```bash
UNDO <filename>
```
**Requirements:**
- Only ONE level of undo (not multiple)
- File-specific, not user-specific (any user can undo any user's change)
- Storage Server maintains undo history
- Must revert the entire WRITE operation (all updates within one WRITE session)

### **[10] INFO - File Metadata**
```bash
INFO <filename>
```
**Display:**
- Filename, Owner, Created timestamp
- Last Modified timestamp, File size (bytes)
- Access list with permissions (RW/R)
- Last accessed timestamp and user

### **[10] DELETE - Remove File**
```bash
DELETE <filename>
```
**Requirements:**
- Only owner can delete
- Update all metadata (access lists)
- Remove from all Storage Servers
**Flow:** Client → NM → SS → NM → Client

### **[15] STREAM - Word-by-Word Display**
```bash
STREAM <filename>
```
**Requirements:**
- Direct Client ↔ SS connection
- Send one word every 0.1 seconds
- Handle SS failure mid-stream with error message
- Display format: word-by-word with delay

### **[10] LIST - All Users**
```bash
LIST
```
**Handled by:** Name Server directly
**Returns:** List of all registered usernames

### **[15] ADDACCESS/REMACCESS - Permissions**
```bash
ADDACCESS -R <filename> <username>  # Read access
ADDACCESS -W <filename> <username>  # Read + Write access
REMACCESS <filename> <username>     # Remove all access
```
**Requirements:**
- Only file owner can modify access
- `-W` grants both read and write
- Owner always has RW access
- Name Server manages access control lists

### **[15] EXEC - Execute Shell Commands**
```bash
EXEC <filename>
```
**Flow:**
1. Client → NM: Execute request
2. NM → SS: Fetch file content
3. NM: Executes commands locally
4. NM → Client: Pipes output
**Security Note:** Execution happens on Name Server

---

## 4. SYSTEM REQUIREMENTS (40 Marks)

### **[10] Data Persistence**
- All files stored persistently on disk
- Metadata (access lists, timestamps) must persist
- Survive Storage Server restarts
- Implementation: File system storage, not in-memory

### **[5] Access Control**
- Enforce read/write permissions
- Owner always has RW
- Check permissions before every operation
- Maintain Access Control Lists (ACLs)

### **[5] Logging**
- **Name Server Logs**: Every request, response, acknowledgment
- **Storage Server Logs**: Every operation
- **Log Format**: Timestamp, IP, Port, Username, Operation, Status
- **Display**: NM prints status messages to terminal
- **Purpose**: Debugging, traceability, monitoring

### **[5] Error Handling**
- Comprehensive error codes system-wide
- Cover: Unauthorized access, file not found, locked resources, system failures
- Clear, informative error messages
- Consistent error codes across all components

### **[15] Efficient Search**
- **Requirement**: Better than O(N) time complexity
- **Suggested Data Structures**: Tries, Hashmaps, BST
- **Caching**: Recent searches cached for faster subsequent requests
- **Implementation**: Name Server maintains efficient file index

---

## 5. SPECIFICATIONS (10 Marks)

### 5.1 Initialization Protocol

#### **Name Server Startup**
- Starts first
- Listens on known IP:Port (publicly known)
- Initializes metadata storage
- Sets up logging

#### **Storage Server Registration**
```
SS → NM on startup:
- SS IP address
- Port for NM connection
- Port for Client connection
- List of existing files
```

#### **Client Registration**
```
Client → NM on startup:
- Username (from user input)
- Client IP
- NM port
- SS port
```

### 5.2 Name Server Operations

**Responsibilities:**
1. Store SS data (locations, files)
2. Route client requests to appropriate SS
3. Provide timely feedback to clients
4. Maintain efficient file index (Trie/HashMap)
5. Execute commands (EXEC operation)

### 5.3 Storage Server Operations

**Capabilities:**
1. Dynamic registration at any time
2. Execute NM commands (create, edit, delete)
3. Direct client connections for READ/WRITE/STREAM
4. Maintain undo history
5. Handle concurrent access with locks

### 5.4 Client-NM-SS Interaction Patterns

#### **Pattern 1: READ, WRITE, STREAM**
```
Client → NM: Request
NM → Client: Returns SS IP:Port
Client ↔ SS: Direct communication
SS → Client: STOP packet on completion
```

#### **Pattern 2: VIEW, INFO, LIST, ACCESS**
```
Client → NM: Request
NM: Processes locally
NM → Client: Returns result
```

#### **Pattern 3: CREATE, DELETE**
```
Client → NM: Request
NM → SS: Forward command
SS: Execute and send ACK
NM → Client: Forward ACK/status
```

#### **Pattern 4: EXEC**
```
Client → NM: Execute request
NM → SS: Fetch file content
SS → NM: File content
NM: Execute commands locally
NM → Client: Pipe output
```

---

## 6. BONUS FEATURES (50 Marks - Optional)

### **[10] Hierarchical Folder Structure**
```bash
CREATEFOLDER <foldername>
MOVE <filename> <foldername>
VIEWFOLDER <foldername>
```
**Requirements:**
- Create folders and subfolders
- Navigate hierarchy during operations
- Update file paths in metadata

### **[15] Checkpoints**
```bash
CHECKPOINT <filename> <checkpoint_tag>
VIEWCHECKPOINT <filename> <checkpoint_tag>
REVERT <filename> <checkpoint_tag>
LISTCHECKPOINTS <filename>
```
**Requirements:**
- Save file state at specific points
- Allow revert to any checkpoint
- Store multiple checkpoints per file

### **[5] Request Access**
- Users request access to files they don't own
- Owner can approve/reject requests
- Store requests in queue
- Owner-side interface to view and process requests

### **[15] Fault Tolerance**

#### **Data Replication**
- Duplicate every file across multiple SSs
- Asynchronous write replication
- NM doesn't wait for replication ACK

#### **Failure Detection**
- NM detects SS failures (heartbeat/timeout)
- Routes requests to replica SSs

#### **Recovery**
- When SS reconnects, sync with replicas
- Match back to current state

### **[5] Unique Factor**
- Innovative feature that differentiates implementation
- Could be: compression, version control, real-time collaboration UI, etc.

---

## 7. TECHNICAL IMPLEMENTATION STRATEGY

### 7.1 Technology Stack
- **Language**: C (POSIX libraries only)
- **Networking**: TCP sockets
- **Concurrency**: Multi-threading (pthread)
- **Storage**: File system (persistent)
- **Debugging**: Wireshark for packet inspection

### 7.2 Data Structures

#### **Name Server:**
```c
// File index (Trie or HashMap)
struct FileIndex {
    char* filename;
    StorageServer* locations[];  // Multiple SSs for replication
    Metadata* metadata;
};

// Metadata
struct Metadata {
    char* owner;
    time_t created;
    time_t last_modified;
    time_t last_accessed;
    char* last_accessed_by;
    int size;
    AccessControlList* acl;
};

// Access Control
struct AccessControlList {
    char* username;
    int permissions;  // READ=1, WRITE=2
    struct AccessControlList* next;
};

// LRU Cache for search
struct SearchCache {
    char* query;
    FileIndex* result;
    time_t timestamp;
};
```

#### **Storage Server:**
```c
// File with undo support
struct File {
    char* name;
    char* content;
    char* previous_content;  // For undo
    pthread_mutex_t sentence_locks[];  // Per-sentence locks
};
```

### 7.3 Concurrency Handling

**Sentence-Level Locking:**
- Use mutex per sentence
- Lock acquired during WRITE session
- Released on ETIRW
- Timeout mechanism for abandoned locks

**Multiple Clients:**
- Name Server: Thread pool for handling client requests
- Storage Server: One thread per client connection

### 7.4 Sentence Parsing Logic

```
Content: "Hello world. How are you?"
Sentences: ["Hello world", "How are you"]

WRITE operations:
- Parse current sentence into words array
- Apply updates by index
- Check for delimiters in new content
- Split into multiple sentences if needed
- Update sentence indices
```

---

## 8. ERROR CODES SYSTEM

```c
#define SUCCESS 0
#define ERR_FILE_NOT_FOUND 1
#define ERR_NO_READ_ACCESS 2
#define ERR_NO_WRITE_ACCESS 3
#define ERR_FILE_EXISTS 4
#define ERR_INVALID_INDEX 5
#define ERR_SENTENCE_LOCKED 6
#define ERR_NOT_OWNER 7
#define ERR_SS_UNAVAILABLE 8
#define ERR_INVALID_COMMAND 9
#define ERR_NETWORK_ERROR 10
```

---

## 9. TESTING SCENARIOS

### Test Case 1: Concurrent Writes
- Two clients write to different sentences → Should succeed
- Two clients write to same sentence → Second should block/error

### Test Case 2: Sentence Splitting
```
Original: "Hello world."
WRITE: Insert "test. more" at word 2
Result: "Hello test." "more world."
Verify: Sentence indices update correctly
```

### Test Case 3: Access Control
- User without access tries READ → Error
- Owner adds access → User can READ
- User without write tries WRITE → Error

### Test Case 4: Storage Server Failure
- SS disconnects during STREAM → Client gets error
- SS reconnects → Re-registers with NM

### Test Case 5: Undo
- User1 writes, User2 undoes → Reverts User1's change
- Verify: Only last change reverted

---

## 10. DEVELOPMENT WORKFLOW

### Phase 1: Basic Infrastructure (Week 1)
1. TCP socket communication (Client-NM, NM-SS, Client-SS)
2. Basic registration protocols
3. Simple CREATE, READ operations

### Phase 2: Core Functionalities (Week 2)
4. WRITE with sentence parsing
5. Sentence-level locking
6. VIEW with all flags
7. DELETE operation

### Phase 3: Advanced Features (Week 3)
8. STREAM implementation
9. UNDO mechanism
10. Access control (ADDACCESS, REMACCESS)
11. EXEC operation
12. INFO with all metadata

### Phase 4: System Requirements (Week 3-4)
13. Data persistence
14. Efficient search (Trie/HashMap)
15. Comprehensive logging
16. Error handling system
17. LRU caching

### Phase 5: Testing & Bonus (Week 4)
18. Extensive testing
19. Bonus features (if time permits)
20. Documentation

---

## 11. KEY DESIGN DECISIONS

### Decision 1: Sentence Delimiter
**Chosen**: Period, exclamation, question mark  
**Rationale**: Balance between user-friendliness and implementation complexity  
**Trade-off**: May split words like "e.g." but avoids newline management complexity

### Decision 2: Single Undo Level
**Rationale**: Simplifies implementation, reduces storage overhead  
**Trade-off**: Less flexibility but meets MVP requirements

### Decision 3: Sentence-Level Locking
**Rationale**: Enables collaborative editing while preventing conflicts  
**Trade-off**: More complex than file-level locking but better concurrency

### Decision 4: Name Server SPOF
**Rationale**: Simplifies architecture for MVP  
**Trade-off**: System down if NM fails (acceptable for v1)

---

## 12. CRITICAL IMPLEMENTATION NOTES

### 🔴 **CRITICAL**: WRITE Operation
- **Most complex feature (30 marks)**
- Must handle: index updates, sentence splitting, concurrent access
- Test extensively with edge cases

### 🔴 **CRITICAL**: Efficient Search
- **Must be better than O(N)**
- Use Trie for prefix matching or HashMap for exact matching
- Implement LRU cache

### 🔴 **CRITICAL**: Concurrency
- Thread-safe data structures
- Proper mutex usage
- Deadlock prevention

### 🔴 **CRITICAL**: Error Handling
- Every operation must have error paths
- Consistent error codes
- Clear error messages

---

## 13. GRADING BREAKDOWN

| Category | Marks | Priority |
|----------|-------|----------|
| VIEW | 10 | High |
| READ | 10 | High |
| CREATE | 10 | High |
| **WRITE** | **30** | **CRITICAL** |
| UNDO | 15 | Medium |
| INFO | 10 | Medium |
| DELETE | 10 | Medium |
| STREAM | 15 | Medium |
| LIST | 10 | Low |
| ACCESS | 15 | Medium |
| EXEC | 15 | Medium |
| **Data Persistence** | 10 | High |
| Access Control | 5 | High |
| Logging | 5 | Medium |
| Error Handling | 5 | High |
| **Efficient Search** | **15** | **High** |
| **Specifications** | 10 | High |
| **TOTAL CORE** | **200** | |
| Bonus Features | 50 | Optional |
| **GRAND TOTAL** | **250** | |

---

## 14. RESOURCES & REFERENCES

### Documentation
- POSIX C Library: https://pubs.opengroup.org/onlinepubs/9699919799/
- TCP Sockets: Stevens' Unix Network Programming
- Distributed File Systems: CMU slides, Apache Hadoop DFS

### Tools
- **Wireshark**: TCP packet debugging
- **netcat**: Client/server stubs for testing
- **gdb**: C debugging
- **valgrind**: Memory leak detection

### Concepts
- LRU Caching algorithms
- Trie data structures
- Multi-threading with pthreads
- File I/O operations
- Socket programming

---

## 15. ASSUMPTIONS TO MAKE

1. **Network**: Reliable TCP (no packet loss handling needed)
2. **Name Server**: Single instance, known IP:Port
3. **File Names**: Unique, no duplicates
4. **Usernames**: Unique, pre-registered
5. **Storage**: Sufficient disk space available
6. **Encoding**: ASCII text only
7. **Clock**: Synchronized across machines (for timestamps)

---

## 16. TEAM COORDINATION

### Module Ownership
- **Member 1**: Name Server (routing, metadata, caching)
- **Member 2**: Storage Server (file operations, locking, undo)
- **Member 3**: Client (command parsing, UI, communication)

### Integration Points
- Protocol definitions (message formats)
- Error code constants
- Log format specifications
- Test scenarios

### Milestones
- **Week 1**: Basic connectivity working
- **Week 2**: Core operations (CREATE, READ, WRITE, DELETE)
- **Week 3**: All user functionalities + system requirements
- **Week 4**: Testing, debugging, bonus features, documentation

---

## 17. FINAL CHECKLIST

### Before Submission
- [ ] All 11 user functionalities working
- [ ] All 5 system requirements implemented
- [ ] Specifications followed (initialization, communication)
- [ ] Extensive testing (concurrent access, edge cases)
- [ ] Error handling for all operations
- [ ] Logging enabled and formatted
- [ ] Data persistence verified (survive restarts)
- [ ] Efficient search (better than O(N))
- [ ] Code documented and modular
- [ ] README with setup instructions
- [ ] Demo prepared

### Bonus (If Time Permits)
- [ ] Hierarchical folders
- [ ] Checkpoints
- [ ] Request access
- [ ] Fault tolerance
- [ ] Unique factor

---

**Remember**: START EARLY. This is a month-long project with no extensions. Communication and coordination are key to success!

**Deadline**: Christmas Launch = ~4 weeks from project start

**Good Luck, Lannisters! 🦁**
