# Manual Testing Guide - LangOS File System

## Current Status
✓ **Name Server** running (PID: 25210, port 8080)  
✓ **Storage Server** running (PID: 31206, port 8081)  

---

## ⚠️ IMPORTANT: Sentence Delimiters

**Sentences are separated by punctuation: `.` `,` `!` `?`**

- ✅ `echo hello.` → ONE sentence
- ✅ `echo hello. date.` → TWO sentences
- ❌ `echo hello date` → ONE sentence (no delimiter!)

**When writing to different sentence numbers:**
```
WRITE file.txt 0
1 first
2 sentence.    <-- MUST end with punctuation!
ETIRW

WRITE file.txt 1
1 second.      <-- This creates sentence 1
ETIRW
```

**Without punctuation, they merge into one sentence!**

---

## Test Instructions

### Open 2 Terminals (alice and bob)

---

### Terminal 1 — Client as **alice**

```bash
cd ~/Documents/OSN/OSN_FINAL\ PROJECT/course-project-lannisters
./bin/client 127.0.0.1 8080
```

When prompted, enter username: **alice**

Then run these commands **one by one** (type each line and press Enter):

```
CREATE testfile.txt
```
Expected: `File Created Successfully!`

```
VIEW
```
Expected: Shows list of files including `testfile.txt`

```
VIEW -l
```
Expected: Shows detailed table with word counts, char counts, timestamps

```
WRITE testfile.txt 0
```
Now enter word updates **one at a time**:
```
1 Hello
2 world
3 this
4 is
5 working
6 perfectly
ETIRW
```
Expected: `Write Successful!`

```
READ testfile.txt
```
Expected: Shows content: `Hello world this is working perfectly`

```
INFO testfile.txt
```
Expected: Shows metadata (owner: alice, permissions, timestamps, etc.)

```
LIST
```
Expected: Shows all registered users including alice and bob

---

### Terminal 2 — Client as **bob**

```bash
cd ~/Documents/OSN/OSN_FINAL\ PROJECT/course-project-lannisters
./bin/client 127.0.0.1 8080
```

When prompted, enter username: **bob**

Try to read alice's file:
```
READ testfile.txt
```
Expected: `Error: No read access` ✅ (Access control working!)

Now **go back to Terminal 1 (alice)** and grant bob read access:
```
ADDACCESS -R testfile.txt bob
```
Expected: `Access granted successfully!`

**Back to Terminal 2 (bob)**, try again:
```
READ testfile.txt
```
Expected: Now bob can see: `Hello world this is working perfectly` ✅

Test write access denial:
```
WRITE testfile.txt 0
```
Expected: `Error: No write access` ✅

**Back to Terminal 1 (alice)**, grant write access:
```
ADDACCESS -W testfile.txt bob
```

**Back to Terminal 2 (bob)**, try writing:
```
WRITE testfile.txt 0
7 added
8 by
9 bob
ETIRW
```
Expected: `Write Successful!`

Verify:
```
READ testfile.txt
```
Expected: `Hello world this is working perfectly added by bob`

---

## Verification Commands (run in any terminal)

Check persistent metadata:
```bash
cd ~/Documents/OSN/OSN_FINAL\ PROJECT/course-project-lannisters

# Show file metadata
cat metadata/files.db | grep testfile.txt

# Show registered users
cat metadata/users.db

# Show physical files
ls -la storage/

# Check server logs
tail -50 logs/name_server.log
tail -50 logs/storage_server.log
```

---

## Test Additional Features

### UNDO (in alice's terminal):
```
WRITE testfile.txt 0
10 mistake
11 here
ETIRW
INFO testfile.txt
```
Expected: Shows more words/chars

```
UNDO testfile.txt
INFO testfile.txt
```
Expected: Word/char counts should decrease (reverted to previous version)

```
READ testfile.txt
```
Expected: The words "mistake here" should be removed

### EXEC with Multiple Sentences:

**CRITICAL:** Each sentence MUST end with `.` or `!` or `?` to be treated as separate!

```
CREATE commands.txt
WRITE commands.txt 0
1 echo
2 Hello.
ETIRW
```
✅ **Correct:** Sentence 0 = `echo Hello.` (ends with `.`)

```
WRITE commands.txt 1
1 date.
ETIRW
```
✅ **Correct:** Sentence 1 = `date.` (ends with `.`)

```
WRITE commands.txt 2
1 pwd.
ETIRW
```
✅ **Correct:** Sentence 2 = `pwd.` (ends with `.`)

```
READ commands.txt
```
Expected: `echo Hello. date. pwd.`

```
EXEC commands.txt
```
Expected: Executes all three commands:
```
$ echo Hello.
Hello.

$ date.
[current date/time]

$ pwd.
[current directory]
```

**Common Mistake:**
```
WRITE commands.txt 0
1 echo
2 Hello      <-- NO PUNCTUATION!
ETIRW

WRITE commands.txt 1
1 world.     <-- This gets MERGED with sentence 0!
ETIRW
```
Result: File contains `echo Hello world.` as ONE sentence, not two!

### DELETE (owner only):
```
DELETE testfile.txt
```
Expected: `File Deleted Successfully!`

Verify it's gone:
```
VIEW
```

---

## Stop Servers (when done testing)

```bash
pkill -f "name_server|storage_server"
```

Or get PIDs and kill:
```bash
pgrep -a "name_server|storage_server"
kill <PID1> <PID2>
```

---

## Summary of What You're Testing

✅ **CREATE** - alice creates file  
✅ **VIEW** - list files (normal & detailed)  
✅ **WRITE** - word-level updates with ETIRW terminator  
✅ **READ** - retrieve file content  
✅ **INFO** - file metadata  
✅ **LIST** - all users  
✅ **Access Control** - bob denied read until alice grants  
✅ **ADDACCESS** - grant read/write permissions  
✅ **Multi-user WRITE** - bob can write after permission granted  
✅ **UNDO** - revert last change  
✅ **DELETE** - owner removes file  
✅ **Persistence** - metadata/files.db, metadata/users.db, storage/ files  

---

## Troubleshooting

If servers crash or hang:
```bash
# Kill and restart
pkill -9 -f "name_server|storage_server"
cd ~/Documents/OSN/OSN_FINAL\ PROJECT/course-project-lannisters
nohup ./bin/name_server 8080 > logs/name_server.log 2>&1 &
sleep 1
nohup ./bin/storage_server 127.0.0.1 8080 8081 ./storage > logs/storage_server.log 2>&1 &
sleep 2
pgrep -a "name_server|storage_server"
```

If port 8080 busy:
```bash
lsof -ti:8080 | xargs kill -9
```

---

**All commands above are copy-paste ready!**
