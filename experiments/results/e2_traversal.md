# E2 traversal time (Table 3)

```
date: 2026-12-20 12:34:46 +0300
kernel: Linux 6.18.33.2-microsoft-standard-WSL2
distribution: Ubuntu 26.04.1 LTS
cpu: AMD Ryzen 5 5600H with Radeon Graphics
cores: 12
ram: 15.3 GiB
filesystem: ext2/ext3 (/home/local-pc/sysprog-project2/experiments/work/e2)
gcc: gcc (Ubuntu 15.2.0-16ubuntu1) 15.2.0
```

Seconds per walk: each run's time is divided by its 10 walks; mean, min and max are over the 3 runs.
Every walk was checked: files, dirs, errors and total bytes equal the values known from the generator.

| Series | Files | Depth | real run 1 | real run 2 | real run 3 | real mean | real min | real max | user mean | sys mean | us per file | dirs | errors |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| files | 1000 | 5 | 0.0040 | 0.0040 | 0.0040 | 0.0040 | 0.0040 | 0.0040 | 0.0007 | 0.0027 | 4.00 | 6 | 0 |
| files | 10000 | 5 | 0.0280 | 0.0320 | 0.0290 | 0.0297 | 0.0280 | 0.0320 | 0.0020 | 0.0273 | 2.97 | 6 | 0 |
| files | 50000 | 5 | 0.1470 | 0.1460 | 0.1400 | 0.1443 | 0.1400 | 0.1470 | 0.0137 | 0.1300 | 2.89 | 6 | 0 |
| files | 100000 | 5 | 0.3030 | 0.3060 | 0.3100 | 0.3063 | 0.3030 | 0.3100 | 0.0313 | 0.2750 | 3.06 | 6 | 0 |
| depth | 10000 | 1 | 0.0270 | 0.0260 | 0.0260 | 0.0263 | 0.0260 | 0.0270 | 0.0030 | 0.0227 | 2.63 | 2 | 0 |
| depth | 10000 | 10 | 0.0330 | 0.0300 | 0.0320 | 0.0317 | 0.0300 | 0.0330 | 0.0047 | 0.0267 | 3.17 | 11 | 0 |
| depth | 10000 | 50 | 0.0470 | 0.0470 | 0.0470 | 0.0470 | 0.0470 | 0.0470 | 0.0030 | 0.0437 | 4.70 | 51 | 0 |
| depth | 10000 | 200 | 0.1120 | 0.1120 | 0.1140 | 0.1127 | 0.1120 | 0.1140 | 0.0030 | 0.1090 | 11.27 | 201 | 0 |
| unreadable | 1000 | 5 | 0.0030 | 0.0030 | 0.0030 | 0.0030 | 0.0030 | 0.0030 | 0.0013 | 0.0010 | 3.00 | 9 | 3 |
