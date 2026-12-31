#!/usr/bin/env python3
import os
import random
import sys

def generate(path: str, num_lines: int, seed: int = 42) -> None:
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

    # Prebuild day timestamps for ultra-fast generation (86400 seconds)
    ts_table = [
        f"2026-02-07 {s // 3600:02d}:{(s % 3600) // 60:02d}:{s % 60:02d}"
        for s in range(86400)
    ]

    # Prebuild formatted templates per (level, msg)
    templates = {
        lvl: [f" - {lvl} - {m}\n" for m in msgs]
        for lvl, msgs in messages.items()
    }

    os.makedirs(os.path.dirname(path), exist_ok=True)
    chunk_size = 50000
    with open(path, "w", buffering=4 * 1024 * 1024) as f:
        buf = []
        for i in range(num_lines):
            # Monotonically increasing across 00:00:00..23:59:59
            sec = (i * 86400) // num_lines
            lvl = levels[rng.randrange(100)]
            tmpl = templates[lvl]
            buf.append(f"[{ts_table[sec]}]{tmpl[rng.randrange(len(tmpl))]}")
            if len(buf) >= chunk_size:
                f.writelines(buf)
                buf.clear()
        if buf:
            f.writelines(buf)

    size_mb = os.path.getsize(path) / (1024 * 1024)
    print(f"Generated {path}: {num_lines:,} lines ({size_mb:.2f} MiB)")

if __name__ == "__main__":
    out_dir = sys.argv[1] if len(sys.argv) > 1 else "/tmp/log_bench"
    targets = sys.argv[2:] if len(sys.argv) > 2 else ["small", "1m", "10m"]
    specs = {
        "small": ("logs_small.log", 50_000),
        "1m": ("logs_1m.log", 1_000_000),
        "10m": ("logs_10m.log", 10_000_000),
    }
    for t in targets:
        fname, count = specs[t]
        generate(os.path.join(out_dir, fname), count, seed=42)
