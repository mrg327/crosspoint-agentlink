// The SD card for the sim: the real HalStorage.h API over POSIX files under sim::sdRoot().
// Each sim instance has its own root, so parallel runs never share files.
#include <HalStorage.h>
#include <WString.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>

#include "SimHost.h"

namespace {
std::string hostPath(const char* p) {
  std::string s = sim::sdRoot();
  if (!p || p[0] != '/') s += '/';
  if (p) s += p;
  return s;
}
bool mkdirs(const std::string& path) {
  std::string cur;
  for (size_t i = 0; i <= path.size(); i++) {
    if (i == path.size() || (path[i] == '/' && i > 0)) {
      cur = path.substr(0, i);
      if (::mkdir(cur.c_str(), 0755) != 0 && errno != EEXIST) return false;
    }
  }
  return true;
}
bool rmTree(const std::string& p) {
  struct stat st {};
  if (lstat(p.c_str(), &st) != 0) return false;
  if (S_ISDIR(st.st_mode)) {
    if (DIR* d = opendir(p.c_str())) {
      while (dirent* e = readdir(d)) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        rmTree(p + "/" + e->d_name);
      }
      closedir(d);
    }
    return ::rmdir(p.c_str()) == 0;
  }
  return ::unlink(p.c_str()) == 0;
}
}  // namespace

class HalFile::Impl {
 public:
  int fd = -1;
  DIR* dir = nullptr;
  std::string sdPath;    // as the firmware named it
  std::string hostDir;   // for directories
  ~Impl() {
    if (fd >= 0) ::close(fd);
    if (dir) closedir(dir);
  }
};

HalStorage HalStorage::instance;
HalStorage::HalStorage() {}
bool HalStorage::begin() { return mkdirs(sim::sdRoot()); }
void HalStorage::prepareForDeepSleep() {}
bool HalStorage::beginUsbDrive() { return false; }
bool HalStorage::disconnectUsbDriveHost() { return false; }
void HalStorage::endUsbDrive() {}
UsbDriveState HalStorage::usbDriveState() const { return UsbDriveState::Unsupported; }
bool HalStorage::usbDriveHostSuspended() const { return false; }
uint64_t HalStorage::sdTotalBytes() { return 8ull << 30; }
bool HalStorage::sdUsedBytes(uint64_t& used) {
  used = 0;
  return true;
}

String HalStorage::readFile(const char* path) {
  std::string out;
  if (!readFileToString("SIM", path, 1u << 24, out)) return String();
  return String(out);
}
bool HalStorage::readFileToStream(const char* path, Print& out, size_t chunk) {
  std::string s;
  if (!readFileToString("SIM", path, 1u << 24, s)) return false;
  (void)chunk;
  out.write(reinterpret_cast<const uint8_t*>(s.data()), s.size());
  return true;
}
bool HalStorage::readFileToString(const char*, const std::string& path, size_t cap, std::string& out) {
  FILE* f = std::fopen(hostPath(path.c_str()).c_str(), "rb");
  if (!f) return false;
  std::fseek(f, 0, SEEK_END);
  const long n = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  bool ok = n > 0 && static_cast<size_t>(n) <= cap;
  if (ok) {
    out.resize(n);
    ok = std::fread(out.data(), 1, n, f) == static_cast<size_t>(n);
  }
  std::fclose(f);
  return ok;
}
bool HalStorage::writeFile(const char* path, const String& content) {
  FILE* f = std::fopen(hostPath(path).c_str(), "wb");
  if (!f) return false;
  const std::string s = content.c_str();
  const bool ok = std::fwrite(s.data(), 1, s.size(), f) == s.size();
  std::fclose(f);
  return ok;
}
bool HalStorage::ensureDirectoryExists(const char* path) { return mkdirs(hostPath(path)); }

HalFile HalStorage::open(const char* path, const oflag_t oflag) {
  const std::string hp = hostPath(path);
  struct stat st {};
  auto impl = std::make_unique<HalFile::Impl>();
  impl->sdPath = path ? path : "";
  if (stat(hp.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
    impl->dir = opendir(hp.c_str());
    impl->hostDir = hp;
    if (!impl->dir) return HalFile();
    return HalFile(std::move(impl));
  }
  // SdFat's O_AT_END only starts at the end; POSIX O_APPEND would pin every write there.
  const bool atEnd = oflag & O_APPEND;
  impl->fd = ::open(hp.c_str(), (oflag & ~O_APPEND), 0644);
  if (impl->fd < 0) return HalFile();
  if (atEnd) lseek(impl->fd, 0, SEEK_END);
  return HalFile(std::move(impl));
}
bool HalStorage::mkdir(const char* path, const bool pFlag) {
  return pFlag ? mkdirs(hostPath(path)) : ::mkdir(hostPath(path).c_str(), 0755) == 0;
}
bool HalStorage::exists(const char* path) {
  struct stat st {};
  return stat(hostPath(path).c_str(), &st) == 0;
}
bool HalStorage::remove(const char* path) { return ::unlink(hostPath(path).c_str()) == 0; }
bool HalStorage::rename(const char* a, const char* b) { return ::rename(hostPath(a).c_str(), hostPath(b).c_str()) == 0; }
bool HalStorage::replaceFile(const char* tmp, const char* path) { return rename(tmp, path); }
bool HalStorage::rmdir(const char* path) { return ::rmdir(hostPath(path).c_str()) == 0; }
bool HalStorage::removeDir(const char* path) { return rmTree(hostPath(path)); }

bool HalStorage::openFileForRead(const char*, const char* path, HalFile& file) {
  file = open(path, O_RDONLY);
  return file.isOpen() && !file.isDirectory();
}
bool HalStorage::openFileForRead(const char* m, const std::string& path, HalFile& file) {
  return openFileForRead(m, path.c_str(), file);
}
bool HalStorage::openFileForWrite(const char*, const char* path, HalFile& file) {
  file = open(path, O_RDWR | O_CREAT | O_TRUNC);
  return file.isOpen();
}
bool HalStorage::openFileForWrite(const char* m, const std::string& path, HalFile& file) {
  return openFileForWrite(m, path.c_str(), file);
}
bool HalStorage::openFileForWrite(const char* m, const String& path, HalFile& file) {
  return openFileForWrite(m, path.c_str(), file);
}

HalFile::HalFile() = default;
HalFile::HalFile(std::unique_ptr<Impl> i) : impl(std::move(i)) {}
HalFile::~HalFile() = default;
HalFile::HalFile(HalFile&&) = default;
HalFile& HalFile::operator=(HalFile&&) = default;

void HalFile::flush() {}
size_t HalFile::getName(char* name, size_t len) {
  if (!impl || !len) return 0;
  const std::string& p = impl->sdPath;
  const std::string base = p.substr(p.find_last_of('/') == std::string::npos ? 0 : p.find_last_of('/') + 1);
  std::snprintf(name, len, "%s", base.c_str());
  return std::strlen(name);
}
size_t HalFile::size() { return fileSize(); }
size_t HalFile::fileSize() { return static_cast<size_t>(fileSize64()); }
uint64_t HalFile::fileSize64() {
  struct stat st {};
  return impl && impl->fd >= 0 && fstat(impl->fd, &st) == 0 ? st.st_size : 0;
}
uint32_t HalFile::modificationTime() {
  struct stat st {};
  return impl && impl->fd >= 0 && fstat(impl->fd, &st) == 0 ? static_cast<uint32_t>(st.st_mtime) : 0;
}
bool HalFile::seek(size_t pos) { return seekSet(pos); }
bool HalFile::seek64(uint64_t pos) { return impl && impl->fd >= 0 && lseek(impl->fd, pos, SEEK_SET) >= 0; }
bool HalFile::seekCur(int64_t off) { return impl && impl->fd >= 0 && lseek(impl->fd, off, SEEK_CUR) >= 0; }
bool HalFile::seekSet(size_t off) { return seek64(off); }
bool HalFile::truncate(uint64_t len) { return impl && impl->fd >= 0 && ftruncate(impl->fd, len) == 0; }
int HalFile::available() const {
  if (!impl || impl->fd < 0) return 0;
  struct stat st {};
  fstat(impl->fd, &st);
  const off_t pos = lseek(impl->fd, 0, SEEK_CUR);
  return static_cast<int>(st.st_size - pos);
}
size_t HalFile::position() const { return impl && impl->fd >= 0 ? lseek(impl->fd, 0, SEEK_CUR) : 0; }
int HalFile::read(void* buf, size_t n) { return impl && impl->fd >= 0 ? static_cast<int>(::read(impl->fd, buf, n)) : -1; }
int HalFile::read() {
  uint8_t b;
  return read(&b, 1) == 1 ? b : -1;
}
size_t HalFile::write(const uint8_t* buf, size_t n) {
  if (!impl || impl->fd < 0) return 0;
  const ssize_t w = ::write(impl->fd, buf, n);
  return w < 0 ? 0 : static_cast<size_t>(w);
}
size_t HalFile::write(const void* buf, size_t n) { return write(static_cast<const uint8_t*>(buf), n); }
size_t HalFile::write(uint8_t b) { return write(&b, 1); }
bool HalFile::isDirectory() const { return impl && impl->dir; }
void HalFile::rewindDirectory() {
  if (impl && impl->dir) rewinddir(impl->dir);
}
bool HalFile::close() {
  impl.reset();
  return true;
}
HalFile HalFile::openNextFile() {
  if (!impl || !impl->dir) return HalFile();
  while (dirent* e = readdir(impl->dir)) {
    if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
    std::string sd = impl->sdPath;
    if (sd.empty() || sd.back() != '/') sd += '/';
    return Storage.open((sd + e->d_name).c_str(), O_RDONLY);
  }
  return HalFile();
}
bool HalFile::isOpen() const { return impl && (impl->fd >= 0 || impl->dir); }
HalFile::operator bool() const { return isOpen(); }
