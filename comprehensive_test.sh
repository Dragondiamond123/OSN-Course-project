#!/bin/bash

echo "=========================================="
echo "  COMPREHENSIVE UNDO TEST"
echo "=========================================="
echo ""

# Test 1: Create file and write first version
echo "[TEST 1] Creating file and writing first version..."
./bin/client 127.0.0.1 8080 << 'EOF' 2>&1 | grep -E "(alice>|Error|Successful|content)" | head -20
alice
alice123
CREATE test1.txt
WRITE test1.txt 1
Hello world this is version one
EXIT
EOF

echo ""
echo "[TEST 1] Reading first version..."
./bin/client 127.0.0.1 8080 << 'EOF' 2>&1 | grep -E "(alice>|Error|Hello)"
alice
alice123
READ test1.txt
EXIT
EOF

echo ""
echo "[TEST 1] Overwriting with second version..."
./bin/client 127.0.0.1 8080 << 'EOF' 2>&1 | grep -E "(alice>|Error|Successful)" | head -10
alice
alice123
WRITE test1.txt 1
This is version two with MISTAKES
EXIT
EOF

echo ""
echo "[TEST 1] Reading second version..."
./bin/client 127.0.0.1 8080 << 'EOF' 2>&1 | grep -E "(alice>|Error|MISTAKES|This)"
alice
alice123
READ test1.txt
EXIT
EOF

echo ""
echo "[TEST 1] Running UNDO to revert to first version..."
./bin/client 127.0.0.1 8080 << 'EOF' 2>&1 | grep -E "(alice>|Error|Undo|Successful)"
alice
alice123
UNDO test1.txt
EXIT
EOF

echo ""
echo "[TEST 1] Reading after UNDO (should show version one)..."
./bin/client 127.0.0.1 8080 << 'EOF' 2>&1 | grep -E "(alice>|Error|Hello|version one)"
alice
alice123
READ test1.txt
EXIT
EOF

echo ""
echo "=========================================="
echo "  TEST COMPLETE"
echo "=========================================="
