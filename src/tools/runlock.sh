#!/bin/bash
cd "$(dirname "$0")"
n=$(echo "$1" | sed 's#[^A-Za-z0-9.]#_#g')
o=../data/scan/lock_$n.json
[ -f "$o" ] && exit 0
timeout 300 python3 -I lockscan.py "$1" "$o" 2>&1 | tail -1
