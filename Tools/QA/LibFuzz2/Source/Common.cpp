#include <algorithm>
// QA LibFuzz2 shared helpers (It's History, a game by Apoth/TP).
#include "Common.h"

#include <cstdio>
#include <cstdlib>
#include <limits>

#if defined(__unix__) || defined(__APPLE__)
#define QA_HAVE_FORK 1
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#endif

namespace qa {

double Mix::nastyDouble() {
  const double inf = std::numeric_limits<double>::infinity();
  switch (next() % 10) {
    case 0: return std::numeric_limits<double>::quiet_NaN();
    case 1: return inf;
    case 2: return -inf;
    case 3: return -1.0;
    case 4: return 1e300;
    case 5: return -1e300;
    case 6: return 4.9e-324;
    case 7: return 0.0;
    case 8: return -0.0;
    default: return 1e15;
  }
}

double Mix::edgeDouble(double lo, double hi) {
  if (chance(0.1)) return nastyDouble();
  if (chance(0.05)) return lo;
  if (chance(0.05)) return hi;
  return uniform(lo, hi);
}

std::string Mix::randomString(size_t maxLen) {
  static const char* const kBits[] = {"{first}", "{other_first}", "{child}", "{name}", "{", "}", "%", "-", " ",
                                      "\n", "\r", "\t", ",", "\"", "\\", "\xC3\xA9", "\xE2\x80\x8B", "\xFF",
                                      "a", "Mara", "love", "made love", "\xEF\xBB\xBF", "%2D", "\x01"};
  std::string s;
  const size_t n = size_t(next() % (maxLen + 1));
  while (s.size() < n) {
    if (chance(0.5)) s += char('a' + int(next() % 26));
    else s += kBits[next() % (sizeof kBits / sizeof kBits[0])];
  }
  return s;
}

std::string Mix::mutate(const std::string& text) {
  std::string t = text;
  const int edits = range(1, 6);
  for (int e = 0; e < edits; ++e) {
    const size_t at = t.empty() ? 0 : size_t(next() % t.size());
    switch (next() % 9) {
      case 0: if (!t.empty()) t[at] = char(next() & 0xFF); break;                 // byte flip
      case 1: t.resize(at); break;                                                // truncate
      case 2: if (!t.empty()) t.erase(at, size_t(range(1, 40))); break;            // cut
      case 3: t.insert(at, randomString(12)); break;                              // splice junk
      case 4: t.insert(at, "1e400"); break;                                       // huge number
      case 5: t.insert(at, "-999999999999"); break;
      case 6: t.insert(at, std::string(size_t(range(1, 200)), '[')); break;        // deep nesting
      case 7: { // duplicate a slice
        if (t.empty()) break;
        const size_t len = size_t(range(1, 200));
        t.insert(at, t.substr(size_t(next() % t.size()), len));
        break;
      }
      default: { // swap a digit
        for (size_t k = at; k < t.size(); ++k)
          if (t[k] >= '0' && t[k] <= '9') { t[k] = char('0' + int(next() % 10)); break; }
        break;
      }
    }
  }
  return t;
}

bool Report::check(bool ok, const std::string& what, const std::string& repro, const char* knownId) {
  ++checks_;
  if (knownId && std::find(knownChecked_.begin(), knownChecked_.end(), knownId) == knownChecked_.end())
    knownChecked_.push_back(knownId);
  if (ok) return true;
  if (knownId) {
    for (size_t i = 0; i < knownSeen_.size(); ++i)
      if (knownSeen_[i] == knownId) { ++knownCount_[i]; return false; }
    knownSeen_.push_back(knownId);
    knownCount_.push_back(1);
    std::printf("KNOWN %s [%s] %s\n      repro: %s\n", lib_, knownId, what.c_str(), repro.c_str());
    return false;
  }
  ++fails_;
  if (failsPrinted_ < 40) {
    ++failsPrinted_;
    std::printf("FAIL %s: %s\n      repro: %s\n", lib_, what.c_str(), repro.c_str());
  }
  return false;
}

void Report::note(const std::string& s) { std::printf("  %s: %s\n", lib_, s.c_str()); }

void Report::summary() const {
  std::printf("%s: %d checks, %d FAIL, %d known findings hit", lib_, checks_, fails_, int(knownSeen_.size()));
  if (!knownSeen_.empty()) {
    std::printf(" (");
    for (size_t i = 0; i < knownSeen_.size(); ++i)
      std::printf("%s%s x%d", i ? ", " : "", knownSeen_[i].c_str(), knownCount_[i]);
    std::printf(")");
  }
  std::printf("\n");
  // A filed finding whose checks all passed: the owning studio fixed it.
  for (const std::string& id : knownChecked_)
    if (std::find(knownSeen_.begin(), knownSeen_.end(), id) == knownSeen_.end())
      std::printf("NOTE %s [%s] no longer reproduces: confirm the fix and drop it from the known list\n", lib_, id.c_str());
}

const char* toString(ProbeResult r) {
  switch (r) {
    case ProbeResult::Ok: return "ok";
    case ProbeResult::Crashed: return "crashed";
    case ProbeResult::Hung: return "hung";
    case ProbeResult::Skipped: return "skipped";
  }
  return "?";
}

ProbeResult probe(const std::function<void()>& fn, int millis) {
#ifdef QA_HAVE_FORK
  std::fflush(stdout);
  std::fflush(stderr);
  const pid_t pid = fork();
  if (pid < 0) return ProbeResult::Skipped;
  if (pid == 0) {
    if (!std::getenv("QA_VERBOSE")) {
      const int devnull = open("/dev/null", O_WRONLY);
      if (devnull >= 0) { dup2(devnull, 1); dup2(devnull, 2); }
    }
    fn();
    std::fflush(stdout);
    _exit(0);
  }
  // Poll so a hang is killed after `millis` (no SIGALRM handler games).
  const long stepNs = 20L * 1000L * 1000L;
  for (long waited = 0; waited < long(millis) * 1000000L; waited += stepNs) {
    int status = 0;
    const pid_t r = waitpid(pid, &status, WNOHANG);
    if (r == pid) {
      if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return ProbeResult::Ok;
      return ProbeResult::Crashed; // a signal, or a sanitizer's non-zero exit
    }
    timespec ts{0, stepNs};
    nanosleep(&ts, nullptr);
  }
  kill(pid, SIGKILL);
  int status = 0;
  waitpid(pid, &status, 0);
  return ProbeResult::Hung;
#else
  (void)fn;
  (void)millis;
  return ProbeResult::Skipped;
#endif
}

bool readFile(const std::string& path, std::string& out) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  out.clear();
  char buf[8192];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
  std::fclose(f);
  return true;
}

std::string fmt(double v) {
  char b[64];
  std::snprintf(b, sizeof b, "%.17g", v);
  return b;
}

} // namespace qa
