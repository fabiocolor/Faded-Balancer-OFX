// Lightweight cross-platform path & filesystem helpers (no std::filesystem).
// Avoids std::filesystem in src/ per the Linux DaVinci Resolve libProResRAW ABI rule.
#ifndef FADED_BALANCER_FS_H
#define FADED_BALANCER_FS_H

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <direct.h>
#include <io.h>
#include <process.h>
#include <sys/stat.h>
#include <windows.h>
#else
#include <dirent.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace fbfs {

inline bool isSep(char c) {
#ifdef _WIN32
  return c == '/' || c == '\\';
#else
  return c == '/';
#endif
}

inline std::string stripTrailingSeps(std::string p) {
  while (p.size() > 1 && isSep(p.back())) {
#ifdef _WIN32
    if (p.size() == 3 && p[1] == ':') break;
#endif
    p.pop_back();
  }
  return p;
}

inline std::string filename(const std::string &path) {
  std::string p = stripTrailingSeps(path);
  size_t pos = p.find_last_of("/\\");
  return (pos == std::string::npos) ? p : p.substr(pos + 1);
}

inline std::string parentPath(const std::string &path) {
  std::string p = stripTrailingSeps(path);
  size_t pos = p.find_last_of("/\\");
  if (pos == std::string::npos) return "";
  if (pos == 0) return p.substr(0, 1);
#ifdef _WIN32
  if (pos == 2 && p[1] == ':') return p.substr(0, 3);
#endif
  return p.substr(0, pos);
}

inline std::string joinPath(const std::string &a, const std::string &b) {
  if (a.empty()) return b;
  if (b.empty()) return a;
  if (isSep(a.back())) return a + b;
  return a + "/" + b;
}

inline bool exists(const std::string &path) {
  struct stat st {};
  return stat(stripTrailingSeps(path).c_str(), &st) == 0;
}

inline bool isRegularFile(const std::string &path) {
  struct stat st {};
  if (stat(stripTrailingSeps(path).c_str(), &st) != 0) return false;
#ifdef _WIN32
  return (st.st_mode & _S_IFREG) != 0;
#else
  return S_ISREG(st.st_mode);
#endif
}

inline bool isDirectory(const std::string &path) {
  struct stat st {};
  if (stat(stripTrailingSeps(path).c_str(), &st) != 0) return false;
#ifdef _WIN32
  return (st.st_mode & _S_IFDIR) != 0;
#else
  return S_ISDIR(st.st_mode);
#endif
}

inline bool createDirectories(const std::string &path) {
  std::string p = stripTrailingSeps(path);
  if (p.empty() || isDirectory(p)) return true;
  std::string parent = parentPath(p);
  if (!parent.empty() && parent != p && !isDirectory(parent)) {
    if (!createDirectories(parent)) return false;
  }
#ifdef _WIN32
  int rc = _mkdir(p.c_str());
#else
  int rc = mkdir(p.c_str(), 0755);
#endif
  return rc == 0 || isDirectory(p);
}

inline bool listRegularFiles(const std::string &dir, std::vector<std::string> &namesOut,
                             std::string &err) {
  namesOut.clear();
#ifdef _WIN32
  std::string pattern = joinPath(dir, "*");
  WIN32_FIND_DATAA fd;
  HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) {
    err = "Cannot list directory: " + dir;
    return false;
  }
  do {
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
      namesOut.emplace_back(fd.cFileName);
    }
  } while (FindNextFileA(h, &fd));
  FindClose(h);
  return true;
#else
  DIR *d = opendir(dir.c_str());
  if (!d) {
    err = "Cannot list directory: " + dir;
    return false;
  }
  while (struct dirent *ent = readdir(d)) {
    const char *name = ent->d_name;
    if (name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'))) continue;
    std::string full = joinPath(dir, name);
    if (isRegularFile(full)) namesOut.emplace_back(name);
  }
  closedir(d);
  return true;
#endif
}

inline std::string canonicalPath(const std::string &path) {
  if (path.empty()) return "";
#ifdef _WIN32
  char buf[MAX_PATH];
  DWORD n = GetFullPathNameA(path.c_str(), MAX_PATH, buf, nullptr);
  return (n > 0 && n < MAX_PATH) ? stripTrailingSeps(std::string(buf, n)) : stripTrailingSeps(path);
#else
  char resolved[PATH_MAX];
  if (realpath(path.c_str(), resolved)) {
    return stripTrailingSeps(std::string(resolved));
  }
  // If target does not exist yet, resolve deepest existing ancestor and append tail.
  std::string cur = stripTrailingSeps(path);
  std::vector<std::string> tail;
  while (!cur.empty()) {
    if (realpath(cur.c_str(), resolved)) {
      std::string out = stripTrailingSeps(std::string(resolved));
      for (auto it = tail.rbegin(); it != tail.rend(); ++it) out = joinPath(out, *it);
      return out;
    }
    std::string p = parentPath(cur);
    if (p == cur) break;
    tail.push_back(filename(cur));
    cur = p;
  }
  char cwd[PATH_MAX];
  if (getcwd(cwd, sizeof(cwd)) && !path.empty() && path[0] != '/') {
    return stripTrailingSeps(joinPath(cwd, path));
  }
  return stripTrailingSeps(path);
#endif
}

inline bool isSameOrInside(const std::string &child, const std::string &parent) {
  std::string c = canonicalPath(child);
  std::string p = canonicalPath(parent);
  if (c.empty() || p.empty()) return false;
  if (c == p) return true;
  if (c.size() <= p.size()) return false;
  return c.compare(0, p.size(), p) == 0 && isSep(c[p.size()]);
}

inline long currentPid() {
#ifdef _WIN32
  return static_cast<long>(_getpid());
#else
  return static_cast<long>(getpid());
#endif
}

inline bool atomicRename(const std::string &tmpPath, const std::string &dstPath, std::string &err) {
#ifdef _WIN32
  if (MoveFileExA(tmpPath.c_str(), dstPath.c_str(),
                  MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    return true;
  }
  err = "Cannot move " + tmpPath + " to " + dstPath;
  return false;
#else
  if (std::rename(tmpPath.c_str(), dstPath.c_str()) == 0) return true;
  err = "Cannot rename " + tmpPath + " to " + dstPath + ": " + std::strerror(errno);
  return false;
#endif
}

inline std::string userCacheDir() {
#ifdef _WIN32
  if (const char *local = std::getenv("LOCALAPPDATA"); local && *local) {
    return joinPath(local, "fabiocolor/faded-balancer-cache");
  }
  return "";
#else
  if (const char *xdg = std::getenv("XDG_CACHE_HOME"); xdg && *xdg) {
    return joinPath(xdg, "fabiocolor/faded-balancer");
  }
  if (const char *home = std::getenv("HOME"); home && *home) {
    return joinPath(home, ".cache/fabiocolor/faded-balancer");
  }
  return "";
#endif
}

}  // namespace fbfs

#endif  // FADED_BALANCER_FS_H
