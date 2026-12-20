#!/bin/sh
# Builds test/hosttest (the portable engine, no Be API) for Linux inside the
# cross-compiler image and runs it against live receivers:
#   tools/host-test.sh <key>=<freq Hz|FM|AM|SW> ...
# or the OpenWebRX band-switch test against a fake local server (no network;
# includes stations at a band edge and one no band holds):
#   tools/host-test.sh switch
# or the band choice for the edge cases and every station of data/receivers.json:
#   tools/host-test.sh fit
set -e
cd "$(dirname "$0")/.."
tar cf - src test data | docker run --rm -i --platform linux/amd64 haiku/cross-compiler:x86_64-r1beta4 sh -c "
	set -e; mkdir -p /w && cd /w && tar xf -
	E='src/SdrClient.cpp src/WebSocket.cpp src/Stations.cpp src/JsonValue.cpp'
	if [ '$1' = switch ]; then
		g++ -std=c++11 -O2 -Wall -Isrc -o owrxswitch test/owrxswitch.cpp \$E -pthread
		exec ./owrxswitch
	fi
	if [ '$1' = fit ]; then
		g++ -std=c++11 -O2 -Wall -Isrc -o edgefit test/edgefit.cpp src/Stations.cpp src/JsonValue.cpp
		exec ./edgefit data/receivers.json
	fi
	g++ -std=c++11 -O2 -Wall -DHAVE_OPENSSL -Isrc -o hosttest test/hosttest.cpp \$E -lssl -lcrypto -pthread
	for a in $*; do ./hosttest data/receivers.json \${a%%=*} \${a#*=} \${SECS:-12} & done; wait"
