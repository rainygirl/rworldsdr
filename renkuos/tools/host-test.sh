#!/bin/sh
# Builds test/hosttest (the portable engine, no Be API) for Linux inside the
# cross-compiler image and runs it against live receivers:
#   tools/host-test.sh <key>=<freq Hz|FM|AM|SW> ...
set -e
cd "$(dirname "$0")/.."
tar cf - src test data | docker run --rm -i --platform linux/amd64 haiku/cross-compiler:x86_64-r1beta4 sh -c "
	set -e; mkdir -p /w && cd /w && tar xf -
	g++ -std=c++11 -O2 -Wall -DHAVE_OPENSSL -Isrc -o hosttest test/hosttest.cpp src/SdrClient.cpp src/WebSocket.cpp src/Stations.cpp src/JsonValue.cpp -lssl -lcrypto -pthread
	for a in $*; do ./hosttest data/receivers.json \${a%%=*} \${a#*=} \${SECS:-12} & done; wait"
