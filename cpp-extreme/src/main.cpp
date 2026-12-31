#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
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

struct BufWriter {
    int fd = -1;
    std::vector<char> buf;

    explicit BufWriter(int target_fd, size_t cap = OUT_BUF_CAP) : fd(target_fd) {
        if (fd >= 0) buf.reserve(cap);
    }

    ~BufWriter() { flush(); }

    void flush() {
        if (fd >= 0 && !buf.empty()) {
            write_all(fd, buf.data(), buf.size());
            buf.clear();
        }
    }

    inline void write(const char* data, size_t len) {
        if (fd < 0 || len == 0) return;
        if (buf.size() + len > buf.capacity()) {
            flush();
            if (len >= buf.capacity()) {
                write_all(fd, data, len);
                return;
            }
        }
        const size_t old = buf.size();
        buf.resize(old + len);
        std::memcpy(buf.data() + old, data, len);
    }

    inline void write_line(const char* line, size_t len) {
        if (fd < 0) return;
        if (buf.size() + len + 1 > buf.capacity()) {
            flush();
            if (len + 1 >= buf.capacity()) {
                write_all(fd, line, len);
                const char nl = '\n';
                write_all(fd, &nl, 1);
                return;
            }
        }
        const size_t old = buf.size();
        buf.resize(old + len + 1);
        std::memcpy(buf.data() + old, line, len);
        buf[old + len] = '\n';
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

// Fast AVX2 newline finder over [p, end). Returns pointer to '\n' or end.
inline const char* find_nl_avx2(const char* p, const char* end) {
    const __m256i nl = _mm256_set1_epi8('\n');
    while (p + 32 <= end) {
        const __m256i chunk = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p));
        const uint32_t mask = static_cast<uint32_t>(_mm256_movemask_epi8(_mm256_cmpeq_epi8(chunk, nl)));
        if (mask != 0) {
            return p + __builtin_ctz(mask);
        }
        p += 32;
    }
    const char* hit = static_cast<const char*>(std::memchr(p, '\n', static_cast<size_t>(end - p)));
    return hit ? hit : end;
}

inline int cmp_sv(std::string_view a, std::string_view b) {
    const size_t minLen = std::min(a.size(), b.size());
    const int c = std::memcmp(a.data(), b.data(), minLen);
    if (c != 0) return c;
    if (a.size() < b.size()) return -1;
    if (a.size() > b.size()) return 1;
    return 0;
}

inline bool line_matches(const char* line, size_t len, const Config& cfg,
                         bool hasFrom, bool hasTo, bool hasLevel,
                         bool fastTs, const char* lvlPtr, size_t lvlLen) {
    // Timestamp extraction & exclusive range check matching original src/loganalyze.cpp
    if (hasFrom || hasTo) {
        std::string_view ts;
        if (len >= 21 && line[0] == '[' && line[20] == ']') {
            ts = std::string_view(line + 1, 19);
            if (fastTs) {
                if (hasFrom && std::memcmp(ts.data(), cfg.fromTime.data(), 19) <= 0) return false;
                if (hasTo && std::memcmp(ts.data(), cfg.toTime.data(), 19) >= 0) return false;
            } else {
                if (hasFrom && cmp_sv(ts, cfg.fromTime) <= 0) return false;
                if (hasTo && cmp_sv(ts, cfg.toTime) >= 0) return false;
            }
        } else {
            const char* ob = static_cast<const char*>(std::memchr(line, '[', len));
            const char* cb = static_cast<const char*>(std::memchr(line, ']', len));
            size_t start = ob ? static_cast<size_t>(ob - line) + 1 : 0;
            size_t endIdx = cb ? static_cast<size_t>(cb - line) : len;
            if (endIdx >= start) {
                ts = std::string_view(line + start, endIdx - start);
            } else {
                ts = std::string_view(line + start, len - start);
            }
            if (hasFrom && cmp_sv(ts, cfg.fromTime) <= 0) return false;
            if (hasTo && cmp_sv(ts, cfg.toTime) >= 0) return false;
        }
    }

    if (!hasLevel) return true;

    // Fast path for standard "[YYYY-MM-DD HH:MM:SS] - LEVEL - ..." format
    if (len >= 24 + lvlLen && line[20] == ']' &&
        line[21] == ' ' && line[22] == '-' && line[23] == ' ') {
        if (std::memcmp(line + 24, lvlPtr, lvlLen) == 0) return true;
        // Fallback: level token might still occur later in payload (original uses line.find(level))
        return ::memmem(line + 24 + lvlLen, len - (24 + lvlLen), lvlPtr, lvlLen) != nullptr;
    }

    return ::memmem(line, len, lvlPtr, lvlLen) != nullptr;
}

struct ChunkResult {
    uint64_t total = 0;
    uint64_t matched = 0;
    std::vector<char> out;
};

template <bool Emit>
inline void scan_chunk(const char* begin, const char* end, const Config& cfg,
                       uint64_t& total, uint64_t& matched, std::vector<char>* out) {
    const bool hasFrom = !cfg.fromTime.empty();
    const bool hasTo = !cfg.toTime.empty();
    const bool hasLevel = !cfg.level.empty();
    const bool fastTs = (!hasFrom || cfg.fromTime.size() == 19) &&
                        (!hasTo || cfg.toTime.size() == 19);
    const char* lvlPtr = cfg.level.data();
    const size_t lvlLen = cfg.level.size();

    const char* p = begin;
    while (p < end) {
        const char* nl = find_nl_avx2(p, end);
        const size_t len = static_cast<size_t>(nl - p);
        total++;

        if (line_matches(p, len, cfg, hasFrom, hasTo, hasLevel, fastTs, lvlPtr, lvlLen)) {
            matched++;
            if constexpr (Emit) {
                const size_t old = out->size();
                out->resize(old + len + 1);
                std::memcpy(out->data() + old, p, len);
                (*out)[old + len] = '\n';
            }
        }
        p = (nl < end) ? (nl + 1) : end;
    }
}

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
            if (i + 1 < argc) {
                cfg.filePath = argv[++i];
            } else {
                std::cerr << "Error: --path requires a value\n";
                return 1;
            }
        } else if (arg == "--level") {
            if (i + 1 < argc) {
                cfg.level = argv[++i];
            } else {
                std::cerr << "Error: --level requires a value\n";
                return 1;
            }
            if (!(cfg.level == "INFO" || cfg.level == "WARN" || cfg.level == "ERROR" || cfg.level == "DEBUG")) {
                std::cerr << "Error: Invalid level.\n";
                return 1;
            }
        } else if (arg == "--out") {
            if (i + 1 < argc) {
                cfg.outPath = argv[++i];
            } else {
                std::cerr << "Error: --out requires a value\n";
                return 1;
            }
        } else if (arg == "--from") {
            if (i + 1 < argc) {
                cfg.fromTime = argv[++i];
            } else {
                std::cerr << "Error: --from requires a value\n";
                return 1;
            }
        } else if (arg == "--to") {
            if (i + 1 < argc) {
                cfg.toTime = argv[++i];
            } else {
                std::cerr << "Error: --to requires a value\n";
                return 1;
            }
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
        hdr.reserve(128);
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
        // Preserve exact quirk of original src/loganalyze.cpp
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

    BufWriter stdoutBuf(STDOUT_FILENO);
    BufWriter fileBuf(outFd);
    stdoutBuf.write(hdr.data(), hdr.size());

    if (fileSize > 0) {
        const size_t nThreads = std::min(cfg.threads, std::max<size_t>(1, fileSize / (1024 * 1024)));
        if (nThreads <= 1) {
            const bool hasFrom = !cfg.fromTime.empty();
            const bool hasTo = !cfg.toTime.empty();
            const bool hasLevel = !cfg.level.empty();
            const bool fastTs = (!hasFrom || cfg.fromTime.size() == 19) &&
                                (!hasTo || cfg.toTime.size() == 19);
            const char* lvlPtr = cfg.level.data();
            const size_t lvlLen = cfg.level.size();
            const char* p = mapped;
            const char* end = mapped + fileSize;
            while (p < end) {
                const char* nl = find_nl_avx2(p, end);
                const size_t len = static_cast<size_t>(nl - p);
                totalLines++;
                if (line_matches(p, len, cfg, hasFrom, hasTo, hasLevel, fastTs, lvlPtr, lvlLen)) {
                    matchedLines++;
                    stdoutBuf.write_line(p, len);
                    if (outFd >= 0) fileBuf.write_line(p, len);
                }
                p = (nl < end) ? (nl + 1) : end;
            }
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
                    scan_chunk<true>(bounds[t], bounds[t + 1], cfg,
                                     results[t].total, results[t].matched, &results[t].out);
                });
            }
            // Main thread processes chunk 0
            results[0].out.reserve(64 * 1024);
            scan_chunk<true>(bounds[0], bounds[1], cfg,
                             results[0].total, results[0].matched, &results[0].out);

            for (auto& w : workers) w.join();

            for (size_t t = 0; t < nThreads; t++) {
                totalLines += results[t].total;
                matchedLines += results[t].matched;
                if (!results[t].out.empty()) {
                    stdoutBuf.write(results[t].out.data(), results[t].out.size());
                    if (outFd >= 0) fileBuf.write(results[t].out.data(), results[t].out.size());
                }
            }
        }
        ::munmap(const_cast<char*>(mapped), fileSize);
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
