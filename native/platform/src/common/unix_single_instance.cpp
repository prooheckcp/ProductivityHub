#if !defined(_WIN32)

#include "common/unix_single_instance.hpp"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include "common/platform_detail.hpp"

namespace shiba::platform::detail {

namespace {

bool makeAddress(const std::filesystem::path& path, sockaddr_un& addr) {
  std::memset(&addr, 0, sizeof(addr));
  addr.sun_family = AF_UNIX;
  const std::string s = path.string();
  if (s.size() + 1 > sizeof(addr.sun_path)) return false;
  std::memcpy(addr.sun_path, s.c_str(), s.size() + 1);
  return true;
}

int newSocket() {
  int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd >= 0) ::fcntl(fd, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
  if (fd >= 0) {
    int one = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
  }
#endif
  return fd;
}

bool writeAll(int fd, const std::string& data) {
  size_t off = 0;
  while (off < data.size()) {
#ifdef MSG_NOSIGNAL
    ssize_t n = ::send(fd, data.data() + off, data.size() - off, MSG_NOSIGNAL);
#else
    ssize_t n = ::send(fd, data.data() + off, data.size() - off, 0);
#endif
    if (n < 0) {
      if (errno == EINTR) continue;
      return false;
    }
    off += static_cast<size_t>(n);
  }
  return true;
}

}  // namespace

bool unixSendArgs(const std::filesystem::path& socketPath, const std::vector<std::string>& args) {
  sockaddr_un addr;
  if (!makeAddress(socketPath, addr)) return false;
  int fd = newSocket();
  if (fd < 0) return false;
  if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    ::close(fd);
    return false;
  }
  bool ok = writeAll(fd, encodeArgs(args));
  ::shutdown(fd, SHUT_WR);
  // Wait for the primary to close its end, so it has the message before we exit.
  char c;
  while (::read(fd, &c, 1) > 0) {
  }
  ::close(fd);
  return ok;
}

UnixSingleInstance::~UnixSingleInstance() { release(); }

bool UnixSingleInstance::acquire(const std::filesystem::path& socketPath, const std::vector<std::string>& args,
                                 ArgsHandler onArgs) {
  release();
  sockaddr_un addr;
  if (!makeAddress(socketPath, addr)) return true;  // can't lock: behave as primary
  for (int attempt = 0; attempt < 2; ++attempt) {
    int fd = newSocket();
    if (fd < 0) return true;
    // Owner-only socket: other users must not be able to inject a deep link.
    mode_t old = ::umask(0077);
    int rc = ::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    ::umask(old);
    if (rc == 0 && ::listen(fd, 8) == 0) {
      listenFd_ = fd;
      path_ = socketPath;
      onArgs_ = std::move(onArgs);
      if (::pipe(wakePipe_) != 0) {
        wakePipe_[0] = wakePipe_[1] = -1;
      }
      thread_ = std::thread([this] { listenLoop(); });
      return true;
    }
    int err = errno;
    ::close(fd);
    if (err != EADDRINUSE) return true;
    if (unixSendArgs(socketPath, args)) return false;
    // Nobody listening: a crashed primary left the file behind.
    ::unlink(socketPath.c_str());
  }
  return true;
}

void UnixSingleInstance::release() {
  if (listenFd_ < 0) return;
  if (wakePipe_[1] >= 0) {
    char c = 1;
    (void)!::write(wakePipe_[1], &c, 1);
  }
  if (thread_.joinable()) thread_.join();
  ::close(listenFd_);
  listenFd_ = -1;
  for (int& fd : wakePipe_) {
    if (fd >= 0) ::close(fd);
    fd = -1;
  }
  ::unlink(path_.c_str());
  path_.clear();
}

void UnixSingleInstance::listenLoop() {
  while (true) {
    pollfd fds[2] = {{listenFd_, POLLIN, 0}, {wakePipe_[0], POLLIN, 0}};
    int n = ::poll(fds, wakePipe_[0] >= 0 ? 2 : 1, -1);
    if (n < 0) {
      if (errno == EINTR) continue;
      return;
    }
    if (wakePipe_[0] >= 0 && (fds[1].revents & POLLIN)) return;
    if (!(fds[0].revents & POLLIN)) continue;
    int client = ::accept(listenFd_, nullptr, nullptr);
    if (client < 0) continue;
    std::string data;
    char buf[4096];
    // A misbehaving client must not hang the listener forever.
    timeval tv{2, 0};
    ::setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    while (data.size() < (1u << 20)) {
      ssize_t r = ::read(client, buf, sizeof(buf));
      if (r < 0 && errno == EINTR) continue;
      if (r <= 0) break;
      data.append(buf, static_cast<size_t>(r));
    }
    ::close(client);
    if (onArgs_) onArgs_(decodeArgs(data));
  }
}

}  // namespace shiba::platform::detail

#endif
