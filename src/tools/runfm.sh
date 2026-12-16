cd "$(dirname "$0")"
n=$(echo "$1" | sed 's#[^A-Za-z0-9.]#_#g')
[ -s ../data/scan/fm_$n.json ] && exit 0
timeout 900 python3 -I owfm.py "$1" ../data/scan/fm_$n.json 2>&1 | tail -1
