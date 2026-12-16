cd "$(dirname "$0")"
n=$(echo "$1" | tr ':/' '__')
[ -s ../data/scan/kiwi_$n.json ] && exit 0
timeout 150 python3 -I kiwiscan.py "$1" ../data/scan/kiwi_$n.json "$2" 2>&1 | tail -1
