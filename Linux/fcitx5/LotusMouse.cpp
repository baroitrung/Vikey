// LotusMouse: see LotusMouse.h. One time event does two jobs: it closes a dead connection outside the IO
// callback (destroying an IO event inside its own callback is unsafe), and it retries the connect every 2 s,
// because the server may start after fcitx5 or restart at any time.
#include "LotusMouse.h"
#include <sys/socket.h>
#include <sys/un.h>
#include <fcntl.h>
#include <pwd.h>
#include <unistd.h>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace {
constexpr uint64_t kRetryUsec = 2'000'000;

std::string defaultName() {
  const passwd* pw = getpwuid(getuid());
  return std::string("lotussocket-") + (pw ? pw->pw_name : "") + "-mouse_socket";
}

// Trust the peer only if it is the Lotus server. The server runs as the uinput_proxy system user, not root,
// so we accept root or any system account (uid < 1000) but never our own uid. The cmdline check alone is not
// enough: a process of this user could exec itself with argv[0] = the server path. A user cannot readlink
// /proc/<pid>/exe of another user's process, but /proc/<pid>/cmdline is world-readable.
bool peerIsLotus(int fd) {
  ucred cred{};
  socklen_t len = sizeof cred;
  if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &len) != 0) return false;
  if (cred.uid == getuid() || !(cred.uid == 0 || cred.uid < 1000)) return false;
  char path[64];
  snprintf(path, sizeof path, "/proc/%d/cmdline", cred.pid);
  int f = open(path, O_RDONLY | O_CLOEXEC);
  if (f < 0) return false;
  char buf[256] = {0};
  ssize_t n = read(f, buf, sizeof buf - 1);
  close(f);
  return n > 0 && strcmp(buf, "/usr/bin/fcitx5-lotus-server") == 0;  // first arg ends at the first NUL
}
}  // namespace

LotusMouse::LotusMouse(fcitx::EventLoop& loop, std::function<void()> onClick, std::string socketName)
    : loop_(loop), onClick_(std::move(onClick)), verify_(socketName.empty()),
      name_(socketName.empty() ? defaultName() : std::move(socketName)) {
  timer_ = loop_.addTimeEvent(CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + kRetryUsec, 0,
                              [this](fcitx::EventSourceTime* t, uint64_t) { return onTimer(t); });
  timer_->setOneShot();
  if (tryConnect()) timer_->setEnabled(false);
}

LotusMouse::~LotusMouse() {
  io_.reset();
  timer_.reset();
  closeFd();
}

void LotusMouse::closeFd() {
  if (fd_ >= 0) close(fd_);
  fd_ = -1;
  dropping_ = false;
}

bool LotusMouse::tryConnect() {
  if (name_.size() + 1 > sizeof(sockaddr_un::sun_path)) return false;
  int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  if (fd < 0) return false;
  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  memcpy(addr.sun_path + 1, name_.data(), name_.size());  // sun_path[0] = 0: abstract name
  socklen_t len = offsetof(sockaddr_un, sun_path) + 1 + name_.size();
  // A Unix socket connect either completes at once or fails (ECONNREFUSED, or EAGAIN when the backlog is
  // full): there is no in-progress state to wait for, so any failure just waits for the next retry.
  if (connect(fd, reinterpret_cast<sockaddr*>(&addr), len) != 0 || (verify_ && !peerIsLotus(fd))) {
    close(fd);
    return false;
  }
  fd_ = fd;
  // The server may still refuse us after accept (it checks that we are /usr/bin/fcitx5); then it closes the
  // socket, we see Hup and retry in 2 s.
  io_ = loop_.addIOEvent(fd_, {fcitx::IOEventFlag::In, fcitx::IOEventFlag::Err, fcitx::IOEventFlag::Hup},
                         [this](fcitx::EventSourceIO*, int fd, fcitx::IOEventFlags flags) { return onReadable(fd, flags); });
  return true;
}

// Mark the connection dead and let the timer close it right away (delay 0), outside this IO callback.
void LotusMouse::drop() {
  dropping_ = true;
  io_->setEnabled(false);
  timer_->setTime(fcitx::now(CLOCK_MONOTONIC));
  timer_->setOneShot();
}

// Read every queued packet, so one wakeup handles a burst of clicks. onClick runs once per 'C'.
bool LotusMouse::onReadable(int fd, fcitx::IOEventFlags flags) {
  int clicks = 0;
  bool dead = false;
  for (;;) {
    char buf[16];
    ssize_t n = recv(fd, buf, sizeof buf, MSG_DONTWAIT);
    if (n > 0) {
      if (buf[0] == 'C') ++clicks;
      continue;
    }
    if (n < 0 && errno == EINTR) continue;
    dead = n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK);  // 0 = the server closed the socket
    break;
  }
  if (dead || (flags & fcitx::IOEventFlag::Err) || (flags & fcitx::IOEventFlag::Hup)) drop();
  for (int i = 0; i < clicks; ++i) onClick_();
  return true;
}

bool LotusMouse::onTimer(fcitx::EventSourceTime* t) {
  if (dropping_) {
    io_.reset();
    closeFd();
  } else if (fd_ < 0 && tryConnect()) {
    return true;  // one-shot: the timer is now off until the next drop
  }
  t->setTime(fcitx::now(CLOCK_MONOTONIC) + kRetryUsec);
  t->setOneShot();
  return true;
}
