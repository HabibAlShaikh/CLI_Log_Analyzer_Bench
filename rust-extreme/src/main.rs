use memchr::{memchr, memchr_iter, memmem};
use memmap2::{Advice, MmapOptions};
use std::env;
use std::fs::{File, OpenOptions};
use std::io::{self, Write};
use std::os::unix::fs::FileTypeExt;
use std::path::Path;
use std::process::ExitCode;

const OUT_BUF_CAP: usize = 512 * 1024;
const SEP_BYTES: u32 = u32::from_le_bytes(*b"] - ");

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

#[derive(Clone, Copy)]
struct PackedTs19 {
    hi: u64,
    mid: u64,
    lo: u32,
}

impl PackedTs19 {
    #[inline(always)]
    fn load(b: &[u8]) -> Self {
        Self {
            hi: u64::from_be_bytes(b[0..8].try_into().unwrap()),
            mid: u64::from_be_bytes(b[8..16].try_into().unwrap()),
            lo: u32::from_be_bytes(b[15..19].try_into().unwrap()),
        }
    }

    #[inline(always)]
    fn cmp_ord(&self, o: &Self) -> std::cmp::Ordering {
        self.hi
            .cmp(&o.hi)
            .then_with(|| self.mid.cmp(&o.mid))
            .then_with(|| self.lo.cmp(&o.lo))
    }
}

struct FastFilter<'a> {
    has_from: bool,
    has_to: bool,
    has_level: bool,
    fast_ts: bool,
    from_time: &'a [u8],
    to_time: &'a [u8],
    from_p: PackedTs19,
    to_p: PackedTs19,
    level: &'a [u8],
    lvl_u32: u32,
    lvl_5th: u8,
    finder: Option<memmem::Finder<'a>>,
}

impl<'a> FastFilter<'a> {
    fn new(from_time: &'a [u8], to_time: &'a [u8], level: &'a [u8]) -> Self {
        let has_from = !from_time.is_empty();
        let has_to = !to_time.is_empty();
        let has_level = !level.is_empty();
        let fast_ts = (!has_from || from_time.len() == 19) && (!has_to || to_time.len() == 19);
        let zero = PackedTs19 { hi: 0, mid: 0, lo: 0 };
        let from_p = if has_from && fast_ts {
            PackedTs19::load(from_time)
        } else {
            zero
        };
        let to_p = if has_to && fast_ts {
            PackedTs19::load(to_time)
        } else {
            zero
        };
        let lvl_u32 = if level.len() >= 4 {
            u32::from_le_bytes(level[0..4].try_into().unwrap())
        } else {
            0
        };
        let lvl_5th = if level.len() == 5 { level[4] } else { 0 };
        let finder = if has_level {
            Some(memmem::Finder::new(level))
        } else {
            None
        };
        Self {
            has_from,
            has_to,
            has_level,
            fast_ts,
            from_time,
            to_time,
            from_p,
            to_p,
            level,
            lvl_u32,
            lvl_5th,
            finder,
        }
    }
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

#[cold]
#[inline(never)]
fn line_matches_slow<const HAS_TIME: bool, const HAS_LEVEL: bool>(
    line: &[u8],
    f: &FastFilter<'_>,
) -> bool {
    if HAS_TIME {
        let start = memchr(b'[', line).map_or(0, |i| i + 1);
        let end_idx = memchr(b']', line).unwrap_or(line.len());
        let ts = if end_idx >= start {
            &line[start..end_idx]
        } else {
            &line[start..]
        };
        if f.has_from && ts <= f.from_time {
            return false;
        }
        if f.has_to && ts >= f.to_time {
            return false;
        }
    }
    if !HAS_LEVEL {
        return true;
    }
    match &f.finder {
        Some(finder) => finder.find(line).is_some(),
        None => true,
    }
}

#[inline(always)]
fn line_matches_spec<const HAS_TIME: bool, const HAS_LEVEL: bool>(
    line: &[u8],
    f: &FastFilter<'_>,
) -> bool {
    if !HAS_TIME && !HAS_LEVEL {
        return true;
    }
    if line.len() >= 21 && line[0] == b'[' && line[20] == b']' {
        if HAS_TIME {
            if f.fast_ts {
                let ts = PackedTs19::load(&line[1..20]);
                if f.has_from && ts.cmp_ord(&f.from_p) != std::cmp::Ordering::Greater {
                    return false;
                }
                if f.has_to && ts.cmp_ord(&f.to_p) != std::cmp::Ordering::Less {
                    return false;
                }
            } else {
                let ts = &line[1..20];
                if f.has_from && ts <= f.from_time {
                    return false;
                }
                if f.has_to && ts >= f.to_time {
                    return false;
                }
            }
        }
        if HAS_LEVEL {
            let lvl_len = f.level.len();
            if line.len() >= 24 + lvl_len {
                let sep = u32::from_le_bytes(line[20..24].try_into().unwrap());
                if sep == SEP_BYTES {
                    let tok = u32::from_le_bytes(line[24..28].try_into().unwrap());
                    if tok == f.lvl_u32 && (lvl_len == 4 || line[28] == f.lvl_5th) {
                        return true;
                    }
                    if let Some(ref finder) = f.finder {
                        return finder.find(&line[24 + lvl_len..]).is_some();
                    }
                }
            }
            if let Some(ref finder) = f.finder {
                return finder.find(line).is_some();
            }
        }
        return true;
    }
    line_matches_slow::<HAS_TIME, HAS_LEVEL>(line, f)
}

fn scan_spec<const HAS_TIME: bool, const HAS_LEVEL: bool, F: FnMut(&[u8])>(
    chunk: &[u8],
    f: &FastFilter<'_>,
    mut emit: F,
) -> (u64, u64) {
    let mut total = 0u64;
    let mut matched = 0u64;
    let mut start = 0usize;
    for nl in memchr_iter(b'\n', chunk) {
        let line = &chunk[start..nl];
        total += 1;
        if line_matches_spec::<HAS_TIME, HAS_LEVEL>(line, f) {
            matched += 1;
            emit(line);
        }
        start = nl + 1;
    }
    if start < chunk.len() {
        let line = &chunk[start..];
        total += 1;
        if line_matches_spec::<HAS_TIME, HAS_LEVEL>(line, f) {
            matched += 1;
            emit(line);
        }
    }
    (total, matched)
}

fn scan_dispatch<F: FnMut(&[u8])>(chunk: &[u8], f: &FastFilter<'_>, emit: F) -> (u64, u64) {
    let has_time = f.has_from || f.has_to;
    match (has_time, f.has_level) {
        (true, true) => scan_spec::<true, true, F>(chunk, f, emit),
        (true, false) => scan_spec::<true, false, F>(chunk, f, emit),
        (false, true) => scan_spec::<false, true, F>(chunk, f, emit),
        (false, false) => scan_spec::<false, false, F>(chunk, f, emit),
    }
}

fn scan_chunk_to_vec(chunk: &[u8], f: &FastFilter<'_>) -> (u64, u64, Vec<u8>) {
    let mut out = Vec::with_capacity(64 * 1024);
    let (total, matched) = scan_dispatch(chunk, f, |line| {
        out.extend_from_slice(line);
        out.push(b'\n');
    });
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

    let stdout = io::stdout();
    let mut stdout_buf = BufOut::new(stdout.lock());

    let mut hdr = String::with_capacity(160);
    hdr.push_str("File: ");
    hdr.push_str(file_path);
    hdr.push_str("\nLevel: ");
    hdr.push_str(level_str);
    hdr.push('\n');

    let meta = match Path::new(file_path).metadata() {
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

    let in_file = match File::open(file_path) {
        Ok(f) => f,
        Err(_) => {
            stdout_buf.write_bytes(hdr.as_bytes());
            stdout_buf.flush();
            eprintln!("Could not open the log file: {file_path}");
            return ExitCode::from(1);
        }
    };
    hdr.push_str("File opened successfully!\n");

    let mut out_buf: Option<BufOut<File>> = None;
    if !out_path.is_empty() {
        match OpenOptions::new()
            .write(true)
            .create(true)
            .truncate(true)
            .open(out_path)
        {
            Ok(f) => {
                out_buf = Some(BufOut::new(f));
                hdr.push_str("File opened successfully!\n");
            }
            Err(_) => {
                stdout_buf.write_bytes(hdr.as_bytes());
                stdout_buf.flush();
                eprintln!("Could not open the out file: {out_path}");
                return ExitCode::from(1);
            }
        }
    }

    stdout_buf.write_bytes(hdr.as_bytes());

    let file_size = meta.len() as usize;
    let mut total_lines = 0u64;
    let mut matched_lines = 0u64;
    let filter = FastFilter::new(from_time.as_bytes(), to_time.as_bytes(), level_str.as_bytes());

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
        let data: &[u8] = unsafe { std::slice::from_raw_parts(mmap.as_ptr(), mmap.len()) };

        let n_threads = threads.min((file_size / (1024 * 1024)).max(1));
        if n_threads <= 1 {
            let (t, m) = scan_dispatch(data, &filter, |line| {
                stdout_buf.write_line(line);
                if let Some(ref mut ob) = out_buf {
                    ob.write_line(line);
                }
            });
            total_lines = t;
            matched_lines = m;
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
                    let f_ref = &filter;
                    handles.push(s.spawn(move || scan_chunk_to_vec(chunk, f_ref)));
                }
                let mut out = Vec::with_capacity(n_threads);
                out.push(scan_chunk_to_vec(&data[bounds[0]..bounds[1]], &filter));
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
        // Skip munmap() on process exit to avoid VMA teardown latency
        std::mem::forget(mmap);
    }

    let footer = format!("Total lines: {total_lines}\nMatched lines: {matched_lines}\n");
    stdout_buf.write_bytes(footer.as_bytes());
    stdout_buf.flush();
    if let Some(ref mut ob) = out_buf {
        ob.flush();
    }

    ExitCode::SUCCESS
}
