#!/usr/bin/env python3
import os
import random
import sys

def generate_structured(path: str, num_lines: int, seed: int = 42) -> None:
    rng = random.Random(seed)
    levels = ["DEBUG"] * 55 + ["INFO"] * 30 + ["WARN"] * 10 + ["ERROR"] * 5
    messages = {
        "DEBUG": [
            "Hardware model detected: Gigabyte Technology Co., Ltd. B550M AORUS PRO-P; UEFI mode: True",
            "Disk layout probe completed for /dev/nvme0n1p2 (ext4, 476.9 GiB)",
            "Creating yescrypt hash with rounds 5 for user profile configuration",
            "Resolved dependency graph for systemd-boot installation in 12 ms",
            "Loaded localization table en_US.UTF-8 with 142 active entries",
            "Checking kernel module availability: amdgpu, nvme, xhci_pci",
            "Scanning PCI bus 0000:00 for active network interfaces",
            "Parsed configuration block [storage] without warnings",
        ],
        "INFO": [
            "Installing packages: base linux linux-firmware networkmanager neovim",
            "Enabling systemd service: NetworkManager.service",
            "Synchronizing package databases with mirror geo.mirror.pkgbuild.com",
            "Partition table written cleanly to /dev/nvme0n1",
            "Mounted root filesystem at /mnt/archinstall",
            "Generated initramfs image for linux 6.12.7-arch1-1",
            "Completed bootloader verification successfully",
        ],
        "WARN": [
            "Mirror response time exceeded 800 ms threshold, retrying fallback",
            "Legacy BIOS compatibility flag ignored in UEFI boot mode",
            "Optional package intel-ucode skipped on AMD Ryzen platform",
            "Slow write throughput detected on temporary cache mountpoint",
            "Clock skew of 2.1 seconds corrected via systemd-timesyncd",
        ],
        "ERROR": [
            "Failed to retrieve package signature from secondary mirror (HTTP 503)",
            "Transient timeout reading SMART attributes from /dev/sda",
            "Could not resolve hostname archlinux.org during preflight check",
            "Command exited with status 1: efibootmgr --verbose",
            "Checksum mismatch while verifying cached tarball, re-downloading",
        ],
    }

    ts_table = [
        f"2026-02-07 {s // 3600:02d}:{(s % 3600) // 60:02d}:{s % 60:02d}"
        for s in range(86400)
    ]
    templates = {
        lvl: [f" - {lvl} - {m}\n" for m in msgs]
        for lvl, msgs in messages.items()
    }

    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", buffering=4 * 1024 * 1024) as f:
        buf = []
        for i in range(num_lines):
            sec = (i * 86400) // num_lines
            lvl = levels[rng.randrange(100)]
            tmpl = templates[lvl]
            buf.append(f"[{ts_table[sec]}]{tmpl[rng.randrange(len(tmpl))]}")
            if len(buf) >= 50000:
                f.writelines(buf)
                buf.clear()
        if buf:
            f.writelines(buf)
    size_mb = os.path.getsize(path) / (1024 * 1024)
    print(f"Generated {path}: {num_lines:,} lines ({size_mb:.2f} MiB)")

def generate_unstructured(path: str, num_lines: int, seed: int = 1337) -> None:
    """Variable prefixes & dynamic level positions that break fixed-offset fast paths."""
    rng = random.Random(seed)
    levels = ["DEBUG"] * 55 + ["INFO"] * 30 + ["WARN"] * 10 + ["ERROR"] * 5
    prefixes = [
        "svc-auth pid=412 ",
        "gateway-edge[9123]: ",
        "worker-pool-07 | ",
        "kernel: ",
        "systemd-journald: node=arch-dev ",
        "",
    ]
    payloads = [
        "request completed cleanly status=200 latency=14ms",
        "connection reset by peer while draining socket buffer",
        "cache miss key=/api/v2/telemetry/session/948120 fallback=db",
        "retrying handshake attempt=2 timeout=1500ms",
        "parsed frame header crc=ok bytes=1024",
        "flushed batch segment to disk duration=3.2ms rows=4096",
    ]
    formats = [
        "{p}[{ts}] level={l} msg=\"{m}\"\n",
        "{p}[{ts}] | {l} | {m}\n",
        "{p}{m} ts=[{ts}] sev={l}\n",
        "host=node1 {p}[{ts}] :: {m} ({l})\n",
    ]
    ts_table = [
        f"2026-02-07 {s // 3600:02d}:{(s % 3600) // 60:02d}:{s % 60:02d}"
        for s in range(86400)
    ]

    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", buffering=4 * 1024 * 1024) as f:
        buf = []
        for i in range(num_lines):
            sec = (i * 86400) // num_lines
            lvl = levels[rng.randrange(100)]
            p = prefixes[rng.randrange(len(prefixes))]
            m = payloads[rng.randrange(len(payloads))]
            fmt = formats[rng.randrange(len(formats))]
            buf.append(fmt.format(p=p, ts=ts_table[sec], l=lvl, m=m))
            if len(buf) >= 50000:
                f.writelines(buf)
                buf.clear()
        if buf:
            f.writelines(buf)
    size_mb = os.path.getsize(path) / (1024 * 1024)
    print(f"Generated {path}: {num_lines:,} lines ({size_mb:.2f} MiB)")

if __name__ == "__main__":
    out_dir = sys.argv[1] if len(sys.argv) > 1 else "/tmp/log_bench"
    targets = sys.argv[2:] if len(sys.argv) > 2 else ["small", "unstructured_small", "1m", "10m", "unstructured_1m"]
    specs = {
        "small": ("logs_small.log", 50_000, generate_structured),
        "unstructured_small": ("logs_unstructured_small.log", 50_000, generate_unstructured),
        "1m": ("logs_1m.log", 1_000_000, generate_structured),
        "10m": ("logs_10m.log", 10_000_000, generate_structured),
        "unstructured_1m": ("logs_unstructured_1m.log", 1_000_000, generate_unstructured),
    }
    for t in targets:
        fname, count, fn = specs[t]
        fn(os.path.join(out_dir, fname), count)
