# E3 effect of inode tracking (Table 4)

```
date: 2026-12-20 12:34:47 +0300
kernel: Linux 6.18.33.2-microsoft-standard-WSL2
distribution: Ubuntu 26.04.1 LTS
cpu: AMD Ryzen 5 5600H with Radeon Graphics
cores: 12
ram: 15.3 GiB
filesystem: ext2/ext3 (/home/local-pc/sysprog-project2/experiments/work/e3)
gcc: gcc (Ubuntu 15.2.0-16ubuntu1) 15.2.0
```

Trees of 1000 files, depth 4; sizes in bytes. Check OK: mydu = generator's unique total = find reference,
mydu -n = generator's duplicated total, and hardlinks_skipped = number of extra links.

| Files with a 2nd link | Extra links | Expected unique | find reference | mydu | Expected duplicated | mydu -n | Difference | Inflation | Check |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 0 % | 0 | 1036900 | 1036900 | 1036900 | 1036900 | 1036900 | 0 | 0.00 % | OK |
| 10 % | 100 | 1036900 | 1036900 | 1036900 | 1141800 | 1141800 | 104900 | 10.12 % | OK |
| 50 % | 500 | 1036900 | 1036900 | 1036900 | 1557500 | 1557500 | 520600 | 50.21 % | OK |
