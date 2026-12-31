#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <immintrin.h>
#include <iostream>
#include <string>
#include <string_view>
#include <sys/mman.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {

constexpr size_t OUT_BUF_CAP = 512 * 1024;

inline void write_all(int fd, const char* data, size_t len) {
    while (len > 0) {
        ssize_t n = ::write(fd, data, len);
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        data += n;
        len -= static_cast<size_t>(n);
    }
}

struct RawBuf {
    char* data = nullptr;
    size_t size = 0;
    size_t cap = 0;

    RawBuf() = default;
    explicit RawBuf(size_t initial_cap) { reserve(initial_cap); }
    ~RawBuf() { std::free(data); }

    RawBuf(const RawBuf&) = delete;
    RawBuf& operator=(const RawBuf&) = delete;
    RawBuf(RawBuf&& o) noexcept : data(o.data), size(o.size), cap(o.cap) {
        o.data = nullptr; o.size = 0; o.cap = 0;
    }
    RawBuf& operator=(RawBuf&& o) noexcept {
        if (this != &o) {
            std::free(data);
            data = o.data; size = o.size; cap = o.cap;
            o.data = nullptr; o.size = 0; o.cap = 0;
        }
        return *this;
    }

    inline void reserve(size_t need_cap) {
        if (need_cap <= cap) return;
        size_t new_cap = cap ? cap * 2 : 64 * 1024;
        if (new_cap < need_cap) new_cap = need_cap;
        char* p = static_cast<char*>(std::realloc(data, new_cap));
        if (!p) std::abort();
        data = p;
        cap = new_cap;
    }

    inline void clear() { size = 0; }

    inline void append_line(const char* src, size_t len) {
        const size_t need = len + 1;
        if (__builtin_expect(size + need > cap, 0)) reserve(size + need);
        std::memcpy(data + size, src, len);
        data[size + len] = '\n';
        size += need;
    }
};

struct BufWriter {
    int fd = -1;
    RawBuf buf;

    explicit BufWriter(int target_fd, size_t cap = OUT_BUF_CAP) : fd(target_fd) {
        if (fd >= 0) buf.reserve(cap);
    }
    ~BufWriter() { flush(); }

    inline void flush() {
        if (fd >= 0 && buf.size > 0) {
            write_all(fd, buf.data, buf.size);
            buf.clear();
        }
    }

    inline void write(const char* data, size_t len) {
        if (fd < 0 || len == 0) return;
        if (__builtin_expect(buf.size + len > buf.cap, 0)) {
            flush();
            if (len >= buf.cap) {
                write_all(fd, data, len);
                return;
            }
        }
        std::memcpy(buf.data + buf.size, data, len);
        buf.size += len;
    }

    inline void write_line(const char* line, size_t len) {
        if (fd < 0) return;
        const size_t need = len + 1;
        if (__builtin_expect(buf.size + need > buf.cap, 0)) {
            flush();
            if (need >= buf.cap) {
                write_all(fd, line, len);
                const char nl = '\n';
                write_all(fd, &nl, 1);
                return;
            }
        }
        std::memcpy(buf.data + buf.size, line, len);
        buf.data[buf.size + len] = '\n';
        buf.size += need;
    }
};

struct Config {
    std::string_view filePath;
    std::string_view level;
    std::string_view outPath;
    std::string_view fromTime;
    std::string_view toTime;
    size_t threads = 1;
};

void printUsage() {
    std::cout << "Usage: \n"
              << "\tloganalyze --file <path> [--level INFO|WARN|ERROR|DEBUG] [--from \"\"YYYY-MM-DD HH:MM:SS\"\"] [--to \"\"YYYY-MM-DD HH:MM:SS\"\"] [--out <path>] \n"
              << " \n"
              << "Options: \n"
              << "  --path     Path to log file (required) \n"
              << "  --level    Filter by log level \n"
              << "  --from     Start timestamp (inclusive) \n"
              << "  --to       End timestamp (inclusive) \n"
              << "  --out      Output file for matched lines \n"
              << "  --help     Show this help message \n";
}

inline int cmp_sv(std::string_view a, std::string_view b) {
    const size_t minLen = std::min(a.size(), b.size());
    const int c = std::memcmp(a.data(), b.data(), minLen);
    if (c != 0) return c;
    return (a.size() > b.size()) - (a.size() < b.size());
}

inline const char* find_nl_avx2(const char* p, const char* end) {
    const __m256i nl = _mm256_set1_epi8('\n');
    while (p + 32 <= end) {
        const __m256i c = _mm256_cmpeq_epi8(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(p)), nl);
        const uint32_t m = static_cast<uint32_t>(_mm256_movemask_epi8(c));
        if (m) return p + __builtin_ctz(m);
        p += 32;
    }
    const char* hit = static_cast<const char*>(std::memchr(p, '\n', static_cast<size_t>(end - p)));
    return hit ? hit : end;
}

// Inline AVX2 packedpair substring search with zero PLT memmem calls on tail
inline bool contains_simd_pair(const char* hay, size_t len, const char* needle, size_t nlen) {
    if (nlen == 0) return true;
    if (len < nlen) return false;
    const __m256i first = _mm256_set1_epi8(needle[0]);
    const __m256i last = _mm256_set1_epi8(needle[nlen - 1]);
    size_t i = 0;
    const size_t limit = len - nlen + 1;
    while (i + 32 <= limit) {
        const __m256i b0 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(hay + i));
        const __m256i b1 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(hay + i + nlen - 1));
        uint32_t mask = static_cast<uint32_t>(_mm256_movemask_epi8(
            _mm256_and_si256(_mm256_cmpeq_epi8(b0, first), _mm256_cmpeq_epi8(b1, last))));
        while (mask) {
            const int bit = __builtin_ctz(mask);
            if (std::memcmp(hay + i + bit, needle, nlen) == 0) return true;
            mask &= mask - 1;
        }
        i += 32;
    }
    const char n0 = needle[0];
    const char nlast = needle[nlen - 1];
    for (; i < limit; i++) {
        if (hay[i] == n0 && hay[i + nlen - 1] == nlast &&
            std::memcmp(hay + i, needle, nlen) == 0) {
            return true;
        }
    }
    return false;
}

struct PackedTs19 {
    uint64_t hi;
    uint64_t mid;
    uint32_t lo;

    static inline PackedTs19 load(const char* p) {
        uint64_t h, m;
        uint32_t l;
        std::memcpy(&h, p, 8);
        std::memcpy(&m, p + 8, 8);
        std::memcpy(&l, p + 15, 4);
        return {__builtin_bswap64(h), __builtin_bswap64(m), __builtin_bswap32(l)};
    }

    inline int cmp(const PackedTs19& o) const {
        if (hi != o.hi) return hi < o.hi ? -1 : 1;
        if (mid != o.mid) return mid < o.mid ? -1 : 1;
        if (lo != o.lo) return lo < o.lo ? -1 : 1;
        return 0;
    }
};

struct FastFilter {
    bool hasFrom = false;
    bool hasTo = false;
    bool hasLevel = false;
    bool fastTs = false;
    std::string_view fromTime;
    std::string_view toTime;
    PackedTs19 fromP{};
    PackedTs19 toP{};
    const char* lvlPtr = nullptr;
    size_t lvlLen = 0;
    uint32_t lvlU32 = 0;
    char lvl5th = 0;
};

inline FastFilter make_filter(const Config& cfg) {
    FastFilter f;
    f.hasFrom = !cfg.fromTime.empty();
    f.hasTo = !cfg.toTime.empty();
    f.hasLevel = !cfg.level.empty();
    f.fromTime = cfg.fromTime;
    f.toTime = cfg.toTime;
    f.fastTs = (!f.hasFrom || cfg.fromTime.size() == 19) &&
               (!f.hasTo || cfg.toTime.size() == 19);
    if (f.hasFrom && f.fastTs) f.fromP = PackedTs19::load(cfg.fromTime.data());
    if (f.hasTo && f.fastTs) f.toP = PackedTs19::load(cfg.toTime.data());
    f.lvlPtr = cfg.level.data();
    f.lvlLen = cfg.level.size();
    if (f.lvlLen >= 4) std::memcpy(&f.lvlU32, f.lvlPtr, 4);
    if (f.lvlLen == 5) f.lvl5th = f.lvlPtr[4];
    return f;
}

template <bool HasTime, bool HasLevel>
__attribute__((noinline))
bool line_matches_slow(const char* line, size_t len, const FastFilter& f) {
    if constexpr (HasTime) {
        const char* ob = static_cast<const char*>(std::memchr(line, '[', len));
        const char* cb = static_cast<const char*>(std::memchr(line, ']', len));
        size_t start = ob ? static_cast<size_t>(ob - line) + 1 : 0;
        size_t endIdx = cb ? static_cast<size_t>(cb - line) : len;
        std::string_view ts = (endIdx >= start)
            ? std::string_view(line + start, endIdx - start)
            : std::string_view(line + start, len - start);
        if (f.hasFrom && cmp_sv(ts, f.fromTime) <= 0) return false;
        if (f.hasTo && cmp_sv(ts, f.toTime) >= 0) return false;
    }
    if constexpr (!HasLevel) return true;
    return contains_simd_pair(line, len, f.lvlPtr, f.lvlLen);
}

template <bool HasTime, bool HasLevel>
inline bool line_matches_spec(const char* line, size_t len, const FastFilter& f) {
    if constexpr (!HasTime && !HasLevel) {
        return true;
    }
    if (__builtin_expect(len >= 21 && line[0] == '[' && line[20] == ']', 1)) {
        if constexpr (HasTime) {
            if (__builtin_expect(f.fastTs, 1)) {
                const PackedTs19 ts = PackedTs19::load(line + 1);
                if (f.hasFrom && ts.cmp(f.fromP) <= 0) return false;
                if (f.hasTo && ts.cmp(f.toP) >= 0) return false;
            } else {
                const std::string_view ts(line + 1, 19);
                if (f.hasFrom && cmp_sv(ts, f.fromTime) <= 0) return false;
                if (f.hasTo && cmp_sv(ts, f.toTime) >= 0) return false;
            }
        }
        if constexpr (HasLevel) {
            if (__builtin_expect(len >= 24 + f.lvlLen, 1)) {
                uint32_t sep;
                std::memcpy(&sep, line + 20, 4);
                if (__builtin_expect(sep == 0x202D205Du, 1)) {
                    uint32_t tok;
                    std::memcpy(&tok, line + 24, 4);
                    if (tok == f.lvlU32 && (f.lvlLen == 4 || line[28] == f.lvl5th)) {
                        return true;
                    }
                    return contains_simd_pair(line + 24 + f.lvlLen, len - (24 + f.lvlLen), f.lvlPtr, f.lvlLen);
                }
            }
            return contains_simd_pair(line, len, f.lvlPtr, f.lvlLen);
        }
        return true;
    }
    return line_matches_slow<HasTime, HasLevel>(line, len, f);
}

// Persistent 64-byte (2x AVX2 YMM) newline scanner: every byte loaded ONCE!
template <bool HasTime, bool HasLevel, typename EmitFn>
inline void scan_64(const char* begin, const char* end, const FastFilter& f,
                    uint64_t& totalOut, uint64_t& matchedOut, EmitFn&& emit) {
    const __m256i nl = _mm256_set1_epi8('\n');
    const char* cur = begin;
    const char* lineStart = begin;
    uint64_t t = 0;
    uint64_t m = 0;

    while (cur + 64 <= end) {
        const __m256i c0 = _mm256_cmpeq_epi8(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(cur)), nl);
        const __m256i c1 = _mm256_cmpeq_epi8(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(cur + 32)), nl);
        uint64_t mask = static_cast<uint32_t>(_mm256_movemask_epi8(c0)) |
                        (static_cast<uint64_t>(static_cast<uint32_t>(_mm256_movemask_epi8(c1))) << 32);
        while (mask) {
            const int bit = __builtin_ctzll(mask);
            const char* nlPos = cur + bit;
            const size_t len = static_cast<size_t>(nlPos - lineStart);
            t++;
            if (line_matches_spec<HasTime, HasLevel>(lineStart, len, f)) {
                m++;
                emit(lineStart, len);
            }
            lineStart = nlPos + 1;
            mask &= mask - 1;
        }
        cur += 64;
    }

    while (cur < end) {
        const char* hit = static_cast<const char*>(std::memchr(cur, '\n', static_cast<size_t>(end - cur)));
        if (!hit) break;
        const size_t len = static_cast<size_t>(hit - lineStart);
        t++;
        if (line_matches_spec<HasTime, HasLevel>(lineStart, len, f)) {
            m++;
            emit(lineStart, len);
        }
        lineStart = hit + 1;
        cur = lineStart;
    }

    if (lineStart < end) {
        const size_t len = static_cast<size_t>(end - lineStart);
        t++;
        if (line_matches_spec<HasTime, HasLevel>(lineStart, len, f)) {
            m++;
            emit(lineStart, len);
        }
    }

    totalOut = t;
    matchedOut = m;
}

template <typename EmitFn>
inline void scan_dispatch(const char* begin, const char* end, const FastFilter& f,
                          uint64_t& totalOut, uint64_t& matchedOut, EmitFn&& emit) {
    const bool hasTime = f.hasFrom || f.hasTo;
    if (hasTime && f.hasLevel) {
        scan_64<true, true>(begin, end, f, totalOut, matchedOut, std::forward<EmitFn>(emit));
    } else if (hasTime) {
        scan_64<true, false>(begin, end, f, totalOut, matchedOut, std::forward<EmitFn>(emit));
    } else if (f.hasLevel) {
        scan_64<false, true>(begin, end, f, totalOut, matchedOut, std::forward<EmitFn>(emit));
    } else {
        scan_64<false, false>(begin, end, f, totalOut, matchedOut, std::forward<EmitFn>(emit));
    }
}

struct ChunkResult {
    uint64_t total = 0;
    uint64_t matched = 0;
    RawBuf out;
};

} // namespace

int main(int argc, char* argv[]) {
    Config cfg;
    int pathCount = 0;

    for (int i = 1; i < argc; i++) {
        std::string_view arg = argv[i];
        if (arg == "--path") {
            pathCount++;
            if (pathCount > 1) {
                std::cerr << "Error: Multiple --path arguments provided. Only one is allowed.\n";
                return 1;
            }
            if (i + 1 < argc) cfg.filePath = argv[++i];
            else { std::cerr << "Error: --path requires a value\n"; return 1; }
        } else if (arg == "--level") {
            if (i + 1 < argc) cfg.level = argv[++i];
            else { std::cerr << "Error: --level requires a value\n"; return 1; }
            if (!(cfg.level == "INFO" || cfg.level == "WARN" || cfg.level == "ERROR" || cfg.level == "DEBUG")) {
                std::cerr << "Error: Invalid level.\n";
                return 1;
            }
        } else if (arg == "--out") {
            if (i + 1 < argc) cfg.outPath = argv[++i];
            else { std::cerr << "Error: --out requires a value\n"; return 1; }
        } else if (arg == "--from") {
            if (i + 1 < argc) cfg.fromTime = argv[++i];
            else { std::cerr << "Error: --from requires a value\n"; return 1; }
        } else if (arg == "--to") {
            if (i + 1 < argc) cfg.toTime = argv[++i];
            else { std::cerr << "Error: --to requires a value\n"; return 1; }
        } else if (arg == "--threads") {
            if (i + 1 < argc) {
                long t = std::strtol(argv[++i], nullptr, 10);
                if (t < 1 || t > 256) {
                    std::cerr << "Error: Invalid --threads value\n";
                    return 1;
                }
                cfg.threads = static_cast<size_t>(t);
            } else {
                std::cerr << "Error: --threads requires a value\n";
                return 1;
            }
        } else if (arg == "--help") {
            printUsage();
            return 0;
        } else {
            std::cerr << "Unknown argument: " << arg << "\n";
            return 1;
        }
    }

    if (!cfg.fromTime.empty() && !cfg.toTime.empty() && cmp_sv(cfg.fromTime, cfg.toTime) > 0) {
        std::cerr << "Invalid time range: --from must be earlier than --to\n";
        return 1;
    }
    if (cfg.filePath.empty()) {
        std::cerr << "Error: --path is required\n";
        return 1;
    }

    std::string pathStr(cfg.filePath);
    struct stat fileStat {};
    if (::stat(pathStr.c_str(), &fileStat) != 0) {
        std::string hdr;
        hdr.append("File: ").append(cfg.filePath).append("\nLevel: ").append(cfg.level).append("\n");
        write_all(STDOUT_FILENO, hdr.data(), hdr.size());
        std::cerr << "Error: file does not exist\n";
        return 1;
    }
    if (!S_ISREG(fileStat.st_mode)) {
        std::string hdr;
        hdr.append("File: ").append(cfg.filePath).append("\nLevel: ").append(cfg.level).append("\n");
        write_all(STDOUT_FILENO, hdr.data(), hdr.size());
        std::cerr << "Error: path is not a regular file\n";
        return 1;
    }

    int inFd = ::open(pathStr.c_str(), O_RDONLY);
    if (inFd < 0) {
        std::string hdr;
        hdr.append("File: ").append(cfg.filePath).append("\nLevel: ").append(cfg.level).append("\n");
        write_all(STDOUT_FILENO, hdr.data(), hdr.size());
        std::cerr << "Could not open the log file: " << cfg.filePath << "\n";
        return 1;
    }

    std::string hdr;
    hdr.reserve(160);
    hdr.append("File: ").append(cfg.filePath)
       .append("\nLevel: ").append(cfg.level)
       .append("\nFile opened successfully!\n");

    int outFd = -1;
    if (!cfg.outPath.empty()) {
        std::string outStr(cfg.outPath);
        outFd = ::open(outStr.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (outFd < 0) {
            write_all(STDOUT_FILENO, hdr.data(), hdr.size());
            std::cerr << "Could not open the out file: " << cfg.outPath << "\n";
            ::close(inFd);
            return 1;
        }
        hdr.append("File opened successfully!\n");
    }

    const size_t fileSize = static_cast<size_t>(fileStat.st_size);
    const char* mapped = nullptr;
    if (fileSize > 0) {
        void* p = ::mmap(nullptr, fileSize, PROT_READ, MAP_PRIVATE, inFd, 0);
        if (p == MAP_FAILED) {
            write_all(STDOUT_FILENO, hdr.data(), hdr.size());
            std::cerr << "Error: mmap failed\n";
            if (outFd >= 0) ::close(outFd);
            ::close(inFd);
            return 1;
        }
        mapped = static_cast<const char*>(p);
        ::madvise(p, fileSize, MADV_SEQUENTIAL);
    }

    uint64_t totalLines = 0;
    uint64_t matchedLines = 0;
    const FastFilter f = make_filter(cfg);

    BufWriter stdoutBuf(STDOUT_FILENO);
    BufWriter fileBuf(outFd);
    stdoutBuf.write(hdr.data(), hdr.size());

    if (fileSize > 0) {
        const size_t nThreads = std::min(cfg.threads, std::max<size_t>(1, fileSize / (1024 * 1024)));
        if (nThreads <= 1) {
            scan_dispatch(mapped, mapped + fileSize, f, totalLines, matchedLines,
                          [&](const char* line, size_t len) {
                              stdoutBuf.write_line(line, len);
                              if (outFd >= 0) fileBuf.write_line(line, len);
                          });
        } else {
            std::vector<const char*> bounds(nThreads + 1);
            bounds[0] = mapped;
            bounds[nThreads] = mapped + fileSize;
            for (size_t t = 1; t < nThreads; t++) {
                const char* raw = mapped + (fileSize * t) / nThreads;
                const char* end = mapped + fileSize;
                if (raw > bounds[t - 1] && raw < end) {
                    const char* nl = find_nl_avx2(raw, end);
                    bounds[t] = (nl < end) ? (nl + 1) : end;
                } else {
                    bounds[t] = bounds[t - 1];
                }
            }

            std::vector<ChunkResult> results(nThreads);
            std::vector<std::thread> workers;
            workers.reserve(nThreads - 1);
            for (size_t t = 1; t < nThreads; t++) {
                workers.emplace_back([&, t]() {
                    results[t].out.reserve(64 * 1024);
                    scan_dispatch(bounds[t], bounds[t + 1], f,
                                  results[t].total, results[t].matched,
                                  [&](const char* line, size_t len) {
                                      results[t].out.append_line(line, len);
                                  });
                });
            }
            results[0].out.reserve(64 * 1024);
            scan_dispatch(bounds[0], bounds[1], f,
                          results[0].total, results[0].matched,
                          [&](const char* line, size_t len) {
                              results[0].out.append_line(line, len);
                          });

            for (auto& w : workers) w.join();

            for (size_t t = 0; t < nThreads; t++) {
                totalLines += results[t].total;
                matchedLines += results[t].matched;
                if (results[t].out.size > 0) {
                    stdoutBuf.write(results[t].out.data, results[t].out.size);
                    if (outFd >= 0) fileBuf.write(results[t].out.data, results[t].out.size);
                }
            }
        }
        // Intentionally skip munmap(): kernel reclaims VMA cleanly on process exit
    }

    char footer[128];
    int flen = std::snprintf(footer, sizeof(footer),
                             "Total lines: %llu\nMatched lines: %llu\n",
                             static_cast<unsigned long long>(totalLines),
                             static_cast<unsigned long long>(matchedLines));
    if (flen > 0) stdoutBuf.write(footer, static_cast<size_t>(flen));

    stdoutBuf.flush();
    fileBuf.flush();
    if (outFd >= 0) ::close(outFd);
    ::close(inFd);
    return 0;
}
