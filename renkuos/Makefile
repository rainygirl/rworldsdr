# Native build on RenkuOS / Haiku (x86_64, or the x86 secondary toolchain on a
# gcc2 hybrid with "setarch x86 make"). Cross builds: tools/cross-build.sh.
NAME = rworldsdr
SRCS = src/main.cpp src/MainWindow.cpp src/Views.cpp src/AudioOut.cpp \
	src/SdrClient.cpp src/WebSocket.cpp src/Stations.cpp src/JsonValue.cpp
CXXFLAGS = -O2 -Wall -Wno-multichar -std=c++11 -Isrc
LIBS = -lbe -lmedia -lnetwork
# wss:// receivers need OpenSSL (pkgman install openssl3_devel)
# (openssl3_x86_devel on a gcc2 hybrid)
ifneq ($(wildcard /boot/system/develop/headers/openssl/ssl.h /boot/system/develop/headers/x86/openssl/ssl.h),)
CXXFLAGS += -DHAVE_OPENSSL
LIBS += -lssl -lcrypto
endif

$(NAME): $(SRCS) src/*.h src/app.rdef
	$(CXX) $(CXXFLAGS) -o $(NAME) $(SRCS) $(LIBS)
	rc -o $(NAME).rsrc src/app.rdef
	xres -o $(NAME) $(NAME).rsrc
	mimeset -f $(NAME)

clean:
	rm -f $(NAME) $(NAME).rsrc

.PHONY: clean
