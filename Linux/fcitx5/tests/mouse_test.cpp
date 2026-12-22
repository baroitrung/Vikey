// Test for LotusMouse against a fake Lotus server on a unique abstract name (never the real socket: that
// would steal the live slot from the running fcitx5). Clicks, server death, reconnect, all on one event loop.
// Build and run, from Linux/fcitx5:
//   g++ -std=c++20 -O1 -I. tests/mouse_test.cpp LotusMouse.cpp -o /tmp/mouse_test $(pkg-config --cflags --libs Fcitx5Utils) && /tmp/mouse_test
#include "LotusMouse.h"
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

using namespace fcitx;

static std::string gName;
static int listenFd = -1, connFd = -1;

static int listenOn() {
  int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  sockaddr_un a{};
  a.sun_family = AF_UNIX;
  memcpy(a.sun_path + 1, gName.data(), gName.size());
  socklen_t len = offsetof(sockaddr_un, sun_path) + 1 + gName.size();
  if (fd < 0 || bind(fd, (sockaddr*)&a, len) != 0 || listen(fd, 5) != 0) { perror("server"); return -1; }
  return fd;
}

int main() {
  gName = "vikey-mouse-test-" + std::to_string(getpid());
  EventLoop loop;
  int clicks = 0, phase = 0;  // 0: first connection, 1: server dead, 2: reconnected
  const char* fail = nullptr;
  auto at = [](uint64_t ms) { return now(CLOCK_MONOTONIC) + ms * 1000; };
  std::unique_ptr<EventSourceIO> acceptEv;
  std::unique_ptr<EventSourceTime> kill, restart, deadline;

  // The fake server: accept, then send the clicks for this phase as separate packets.
  auto startServer = [&] {
    listenFd = listenOn();
    acceptEv = loop.addIOEvent(listenFd, IOEventFlag::In, [&](EventSourceIO*, int fd, IOEventFlags) {
      int c = accept4(fd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
      if (c < 0) return true;
      connFd = c;
      if (phase == 0) { send(c, "C", 1, MSG_NOSIGNAL); send(c, "C", 1, MSG_NOSIGNAL); }
      else send(c, "C", 1, MSG_NOSIGNAL);
      return true;
    });
  };
  startServer();
  if (listenFd < 0) return 1;

  LotusMouse mouse(loop, [&] {
    ++clicks;
    if (phase == 0 && clicks == 2) {
      // Server dies: close both sockets. Restart it 3 s later, so one 2 s retry fails before the next one connects.
      phase = 1;
      kill = loop.addTimeEvent(CLOCK_MONOTONIC, at(0), 0, [&](EventSourceTime*, uint64_t) {
        acceptEv.reset(); close(connFd); close(listenFd); connFd = listenFd = -1;
        restart = loop.addTimeEvent(CLOCK_MONOTONIC, at(3000), 0, [&](EventSourceTime*, uint64_t) {
          if (mouse.connected()) { fail = "still connected after the server closed"; loop.exit(); return true; }
          startServer();
          return true;
        });
        return true;
      });
    } else if (phase == 1 && clicks == 3) {
      phase = 2;
      if (!mouse.connected()) fail = "click came in but connected() is false";
      loop.exit();
    }
  }, gName);

  if (!mouse.connected()) { printf("FAIL: no first connection\n"); return 1; }
  deadline = loop.addTimeEvent(CLOCK_MONOTONIC, at(8000), 0, [&](EventSourceTime*, uint64_t) {
    fail = "timeout"; loop.exit(); return true;
  });
  loop.exec();

  if (!fail && clicks != 3) fail = "wrong click count";
  if (fail) { printf("FAIL: %s (clicks=%d phase=%d)\n", fail, clicks, phase); return 1; }
  printf("PASS: 2 clicks, server restart, reconnect, 1 more click (total %d)\n", clicks);
  return 0;
}
