use memchr::{memchr, memchr_iter, memmem};
use memmap2::{Advice, MmapOptions};
use std::env;
use std::fs::{File, OpenOptions};
use std::io::{self, Write};
use std::os::unix::fs::FileTypeExt;
use std::path::Path;
use std::process::ExitCode;

const OUT_BUF_CAP: usize = 512 * 1024;

struct BufOut<W: Write> {
    inner: W,
    buf: Vec<u8>,
}

impl<W: Write> BufOut<W> {
    fn new(inner: W) -> Self {
        Self {
            inner,
            buf: Vec::with_capacity(OUT_BUF_CAP),
        }
    }

    #[inline(always)]
    fn write_bytes(&mut self, data: &[u8]) {
        if data.is_empty() {
            return;
        }
        if self.buf.len() + data.len() > self.buf.capacity() {
            self.flush();
            if data.len() >= self.buf.capacity() {
                let _ = self.inner.write_all(data);
                return;
            }
        }
        self.buf.extend_from_slice(data);
    }

    #[inline(always)]
    fn write_line(&mut self, line: &[u8]) {
        let need = line.len() + 1;
        if self.buf.len() + need > self.buf.capacity() {
            self.flush();
            if need >= self.buf.capacity() {
                let _ = self.inner.write_all(line);
                let _ = self.inner.write_all(b"\n");
                return;
            }
        }
        self.buf.extend_from_slice(line);
        self.buf.push(b'\n');
    }

    #[inline]
    fn flush(&mut self) {
        if !self.buf.is_empty() {
            let _ = self.inner.write_all(&self.buf);
            self.buf.clear();
        }
    }
}

struct Config<'a> {
    file_path: &'a str,
    level: &'a [u8],
    level_str: &'a str,
    out_path: &'a str,
    from_time: &'a [u8],
    to_time: &'a [u8],
    threads: usize,
}

fn print_usage() {
    print!(
        "Usage: \n\
         \tloganalyze --file <path> [--level INFO|WARN|ERROR|DEBUG] [--from \"\"YYYY-MM-DD HH:MM:SS\"\"] [--to \"\"YYYY-MM-DD HH:MM:SS\"\"] [--out <path>] \n\
         \n\
         Options: \n\
         \x20 --path     Path to log file (required) \n\
         \x20 --level    Filter by log level \n\
         \x20 --from     Start timestamp (inclusive) \n\
         \x20 --to       End timestamp (inclusive) \n\
         \x20 --out      Output file for matched lines \n\
         \x20 --help     Show this help message \n"
    );
}

#[inline(always)]
fn line_matches(
    line: &[u8],
    cfg: &Config<'_>,
    has_from: bool,
    has_to: bool,
    has_level: bool,
    fast_ts: bool,
    finder: Option<&memmem::Finder<'_>>,
) -> bool {
    if has_from || has_to {
        if line.len() >= 21 && line[0] == b'[' && line[20] == b']' {
            let ts = &line[1..20];
            if fast_ts {
                let ts19: &[u8; 19] = ts.try_into().unwrap();
                if has_from && ts19 <= <&[u8; 19]>::try_from(cfg.from_time).unwrap() {
                    return false;
                }
                if has_to && ts19 >= <&[u8; 19]>::try_from(cfg.to_time).unwrap() {
                    return false;
                }
            } else {
                if has_from && ts <= cfg.from_time {
                    return false;
                }
                if has_to && ts >= cfg.to_time {
                    return false;
                }
            }
        } else {
            let start = memchr(b'[', line).map_or(0, |i| i + 1);
            let end_idx = memchr(b']', line).unwrap_or(line.len());
            let ts = if end_idx >= start {
                &line[start..end_idx]
            } else {
                &line[start..]
            };
            if has_from && ts <= cfg.from_time {
                return false;
            }
            if has_to && ts >= cfg.to_time {
                return false;
            }
        }
    }

    if !has_level {
        return true;
    }

    let lvl = cfg.level;
    let lvl_len = lvl.len();
    if line.len() >= 24 + lvl_len
        && line[20] == b']'
        && line[21] == b' '
        && line[22] == b'-'
        && line[23] == b' '
    {
        if &line[24..24 + lvl_len] == lvl {
            return true;
        }
        if let Some(f) = finder {
            return f.find(&line[24 + lvl_len..]).is_some();
        }
    }

    match finder {
        Some(f) => f.find(line).is_some(),
        None => true,
    }
}

fn scan_chunk_to_vec(chunk: &[u8], cfg: &Config<'_>) -> (u64, u64, Vec<u8>) {
    let has_from = !cfg.from_time.is_empty();
    let has_to = !cfg.to_time.is_empty();
    let has_level = !cfg.level.is_empty();
    let fast_ts = (!has_from || cfg.from_time.len() == 19) && (!has_to || cfg.to_time.len() == 19);
    let finder = if has_level {
        Some(memmem::Finder::new(cfg.level))
    } else {
        None
    };

    let mut total = 0u64;
    let mut matched = 0u64;
    let mut out = Vec::with_capacity(64 * 1024);

    let mut start = 0usize;
    for nl in memchr_iter(b'\n', chunk) {
        let line = &chunk[start..nl];
        total += 1;
        if line_matches(line, cfg, has_from, has_to, has_level, fast_ts, finder.as_ref()) {
            matched += 1;
            out.extend_from_slice(line);
            out.push(b'\n');
        }
        start = nl + 1;
    }
    if start < chunk.len() {
        let line = &chunk[start..];
        total += 1;
        if line_matches(line, cfg, has_from, has_to, has_level, fast_ts, finder.as_ref()) {
            matched += 1;
            out.extend_from_slice(line);
            out.push(b'\n');
        }
    }
    (total, matched, out)
}

fn main() -> ExitCode {
    let args: Vec<String> = env::args().skip(1).collect();
    let mut file_path = "";
    let mut level_str = "";
    let mut out_path = "";
    let mut from_time = "";
    let mut to_time = "";
    let mut threads: usize = 1;
    let mut path_count = 0usize;

    let mut i = 0;
    while i < args.len() {
        match args[i].as_str() {
            "--path" => {
                path_count += 1;
                if path_count > 1 {
                    eprintln!("Error: Multiple --path arguments provided. Only one is allowed.");
                    return ExitCode::from(1);
                }
                i += 1;
                if i < args.len() {
                    file_path = args[i].as_str();
                } else {
                    eprintln!("Error: --path requires a value");
                    return ExitCode::from(1);
                }
            }
            "--level" => {
                i += 1;
                if i < args.len() {
                    level_str = args[i].as_str();
                } else {
                    eprintln!("Error: --level requires a value");
                    return ExitCode::from(1);
                }
                if !matches!(level_str, "INFO" | "WARN" | "ERROR" | "DEBUG") {
                    eprintln!("Error: Invalid level.");
                    return ExitCode::from(1);
                }
            }
            "--out" => {
                i += 1;
                if i < args.len() {
                    out_path = args[i].as_str();
                } else {
                    eprintln!("Error: --out requires a value");
                    return ExitCode::from(1);
                }
            }
            "--from" => {
                i += 1;
                if i < args.len() {
                    from_time = args[i].as_str();
                } else {
                    eprintln!("Error: --from requires a value");
                    return ExitCode::from(1);
                }
            }
            "--to" => {
                i += 1;
                if i < args.len() {
                    to_time = args[i].as_str();
                } else {
                    eprintln!("Error: --to requires a value");
                    return ExitCode::from(1);
                }
            }
            "--threads" => {
                i += 1;
                if i < args.len() {
                    match args[i].parse::<usize>() {
                        Ok(t) if (1..=256).contains(&t) => threads = t,
                        _ => {
                            eprintln!("Error: Invalid --threads value");
                            return ExitCode::from(1);
                        }
                    }
                } else {
                    eprintln!("Error: --threads requires a value");
                    return ExitCode::from(1);
                }
            }
            "--help" => {
                print_usage();
                return ExitCode::SUCCESS;
            }
            other => {
                eprintln!("Unknown argument: {other}");
                return ExitCode::from(1);
            }
        }
        i += 1;
    }

    if !from_time.is_empty() && !to_time.is_empty() && from_time > to_time {
        eprintln!("Invalid time range: --from must be earlier than --to");
        return ExitCode::from(1);
    }
    if file_path.is_empty() {
        eprintln!("Error: --path is required");
        return ExitCode::from(1);
    }

    let cfg = Config {
        file_path,
        level: level_str.as_bytes(),
        level_str,
        out_path,
        from_time: from_time.as_bytes(),
        to_time: to_time.as_bytes(),
        threads,
    };

    let stdout = io::stdout();
    let mut stdout_buf = BufOut::new(stdout.lock());

    let mut hdr = String::with_capacity(160);
    hdr.push_str("File: ");
    hdr.push_str(cfg.file_path);
    hdr.push_str("\nLevel: ");
    hdr.push_str(cfg.level_str);
    hdr.push('\n');

    let meta = match Path::new(cfg.file_path).metadata() {
        Ok(m) => m,
        Err(_) => {
            stdout_buf.write_bytes(hdr.as_bytes());
            stdout_buf.flush();
            eprintln!("Error: file does not exist");
            return ExitCode::from(1);
        }
    };
    let ft = meta.file_type();
    if !ft.is_file() || ft.is_fifo() {
        stdout_buf.write_bytes(hdr.as_bytes());
        stdout_buf.flush();
        eprintln!("Error: path is not a regular file");
        return ExitCode::from(1);
    }

    let in_file = match File::open(cfg.file_path) {
        Ok(f) => f,
        Err(_) => {
            stdout_buf.write_bytes(hdr.as_bytes());
            stdout_buf.flush();
            eprintln!("Could not open the log file: {}", cfg.file_path);
            return ExitCode::from(1);
        }
    };
    hdr.push_str("File opened successfully!\n");

    let mut out_buf: Option<BufOut<File>> = None;
    if !cfg.out_path.is_empty() {
        match OpenOptions::new()
            .write(true)
            .create(true)
            .truncate(true)
            .open(cfg.out_path)
        {
            Ok(f) => {
                out_buf = Some(BufOut::new(f));
                // Preserve exact quirk of original src/loganalyze.cpp
                hdr.push_str("File opened successfully!\n");
            }
            Err(_) => {
                stdout_buf.write_bytes(hdr.as_bytes());
                stdout_buf.flush();
                eprintln!("Could not open the out file: {}", cfg.out_path);
                return ExitCode::from(1);
            }
        }
    }

    stdout_buf.write_bytes(hdr.as_bytes());

    let file_size = meta.len() as usize;
    let mut total_lines = 0u64;
    let mut matched_lines = 0u64;

    if file_size > 0 {
        let mmap = match unsafe { MmapOptions::new().map(&in_file) } {
            Ok(m) => m,
            Err(_) => {
                stdout_buf.flush();
                eprintln!("Error: mmap failed");
                return ExitCode::from(1);
            }
        };
        let _ = mmap.advise(Advice::Sequential);
        let data: &[u8] = &mmap;

        let n_threads = cfg.threads.min((file_size / (1024 * 1024)).max(1));
        if n_threads <= 1 {
            let has_from = !cfg.from_time.is_empty();
            let has_to = !cfg.to_time.is_empty();
            let has_level = !cfg.level.is_empty();
            let fast_ts =
                (!has_from || cfg.from_time.len() == 19) && (!has_to || cfg.to_time.len() == 19);
            let finder = if has_level {
                Some(memmem::Finder::new(cfg.level))
            } else {
                None
            };

            let mut start = 0usize;
            for nl in memchr_iter(b'\n', data) {
                let line = &data[start..nl];
                total_lines += 1;
                if line_matches(line, &cfg, has_from, has_to, has_level, fast_ts, finder.as_ref()) {
                    matched_lines += 1;
                    stdout_buf.write_line(line);
                    if let Some(ref mut ob) = out_buf {
                        ob.write_line(line);
                    }
                }
                start = nl + 1;
            }
            if start < data.len() {
                let line = &data[start..];
                total_lines += 1;
                if line_matches(line, &cfg, has_from, has_to, has_level, fast_ts, finder.as_ref()) {
                    matched_lines += 1;
                    stdout_buf.write_line(line);
                    if let Some(ref mut ob) = out_buf {
                        ob.write_line(line);
                    }
                }
            }
        } else {
            let mut bounds = vec![0usize; n_threads + 1];
            bounds[n_threads] = file_size;
            for t in 1..n_threads {
                let raw = (file_size * t) / n_threads;
                if raw > bounds[t - 1] && raw < file_size {
                    bounds[t] = memchr(b'\n', &data[raw..]).map_or(file_size, |off| raw + off + 1);
                } else {
                    bounds[t] = bounds[t - 1];
                }
            }

            let results: Vec<(u64, u64, Vec<u8>)> = std::thread::scope(|s| {
                let mut handles = Vec::with_capacity(n_threads - 1);
                for t in 1..n_threads {
                    let chunk = &data[bounds[t]..bounds[t + 1]];
                    let cfg_ref = &cfg;
                    handles.push(s.spawn(move || scan_chunk_to_vec(chunk, cfg_ref)));
                }
                let mut out = Vec::with_capacity(n_threads);
                out.push(scan_chunk_to_vec(&data[bounds[0]..bounds[1]], &cfg));
                for h in handles {
                    out.push(h.join().unwrap());
                }
                out
            });

            for (t, m, buf) in results {
                total_lines += t;
                matched_lines += m;
                if !buf.is_empty() {
                    stdout_buf.write_bytes(&buf);
                    if let Some(ref mut ob) = out_buf {
                        ob.write_bytes(&buf);
                    }
                }
            }
        }
    }

    let footer = format!("Total lines: {total_lines}\nMatched lines: {matched_lines}\n");
    stdout_buf.write_bytes(footer.as_bytes());
    stdout_buf.flush();
    if let Some(ref mut ob) = out_buf {
        ob.flush();
    }

    ExitCode::SUCCESS
}
