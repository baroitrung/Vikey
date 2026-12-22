// LotusMouse: listens for mouse clicks from the Lotus uinput server (fcitx5-lotus-server).
// A click means the caret may have moved, so the IME should end the word being typed.
// The server sends one 1-byte packet 'C' per pointer button press on an abstract SEQPACKET socket.
// Everything runs on the fcitx5 event loop: no thread, no blocking call.
#pragma once
#include <fcitx-utils/event.h>
#include <functional>
#include <memory>
#include <string>

class LotusMouse {
public:
  // onClick runs on the event loop thread, once per 'C' received. It must not destroy this object.
  // An empty socketName means the real one, lotussocket-<user>-mouse_socket, and turns on the peer check.
  // A non-empty name is for tests: the peer check is skipped.
  LotusMouse(fcitx::EventLoop& loop, std::function<void()> onClick, std::string socketName = "");
  ~LotusMouse();
  LotusMouse(const LotusMouse&) = delete;
  LotusMouse& operator=(const LotusMouse&) = delete;
  bool connected() const { return fd_ >= 0 && !dropping_; }

private:
  bool tryConnect();
  bool onReadable(int fd, fcitx::IOEventFlags flags);
  bool onTimer(fcitx::EventSourceTime* t);
  void drop();
  void closeFd();

  fcitx::EventLoop& loop_;
  std::function<void()> onClick_;
  bool verify_;  // declared before name_: it reads socketName before name_ moves it
  std::string name_;
  int fd_ = -1;
  bool dropping_ = false;  // the connection is dead; the timer closes it (never inside the IO callback)
  std::unique_ptr<fcitx::EventSourceIO> io_;
  std::unique_ptr<fcitx::EventSourceTime> timer_;  // retry, and deferred close
};
