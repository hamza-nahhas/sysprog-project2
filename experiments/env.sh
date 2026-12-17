#!/usr/bin/env bash
# experiments/env.sh - describes the machine and file system a measurement ran on.
# Each experiment script writes this output at the top of its result file.

os_name() {
    if [ -r /etc/os-release ]; then
        (. /etc/os-release && printf '%s\n' "${PRETTY_NAME:-unknown}")
    else
        echo "unknown"
    fi
}

echo "date: $(date '+%Y-%m-%d %H:%M:%S %z')"
echo "kernel: $(uname -sr)"
echo "distribution: $(os_name)"
echo "cpu: $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2- | sed 's/^ *//')"
echo "cores: $(nproc)"
echo "ram: $(awk '/^MemTotal/ {printf "%.1f GiB", $2 / 1048576}' /proc/meminfo)"
# the measured files live in the current directory, so its file system matters
echo "filesystem: $(stat -f -c %T .) ($(pwd))"
echo "gcc: $(gcc --version | head -n 1)"
