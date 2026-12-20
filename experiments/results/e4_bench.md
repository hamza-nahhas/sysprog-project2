# E4 copy benchmark (Table 5)

```
date: 2026-12-19 18:31:38 +0300
kernel: Linux 5.15.167.4-microsoft-standard-WSL2
distribution: Ubuntu 24.04.3 LTS
cpu: Intel(R) Core(TM) Ultra 5 125H
cores: 18
ram: 7.5 GiB
filesystem: ext2/ext3 (/home/hamzag/sysprog-project2/experiments/work/e4)
gcc: gcc (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0
```

Seconds per copy of the 20 MiB random file. Each run's time is divided by its number of copies;
mean, min and max are over the 3 runs. cmp: size and content of every target compared with the source.

| Method | Buffer (B) | Copies per run | real run 1 | real run 2 | real run 3 | real mean | real min | real max | user mean | sys mean | cmp |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| A | 1 | 1 | 13.9700 | 14.1500 | 14.2300 | 14.1167 | 13.9700 | 14.2300 | 1.3667 | 12.7400 | identical |
| B | 128 | 10 | 0.1180 | 0.1200 | 0.1180 | 0.1187 | 0.1180 | 0.1200 | 0.0123 | 0.1030 | identical |
| B | 1024 | 10 | 0.0240 | 0.0240 | 0.0230 | 0.0237 | 0.0230 | 0.0240 | 0.0010 | 0.0203 | identical |
| B | 8192 | 10 | 0.0130 | 0.0120 | 0.0120 | 0.0123 | 0.0120 | 0.0130 | 0.0000 | 0.0100 | identical |
| B | 65536 | 10 | 0.0110 | 0.0110 | 0.0120 | 0.0113 | 0.0110 | 0.0120 | 0.0000 | 0.0097 | identical |
| C | 1 | 10 | 0.0790 | 0.0770 | 0.0760 | 0.0773 | 0.0760 | 0.0790 | 0.0600 | 0.0147 | identical |
| D | 128 | 10 | 0.0160 | 0.0160 | 0.0160 | 0.0160 | 0.0160 | 0.0160 | 0.0037 | 0.0110 | identical |
| D | 1024 | 10 | 0.0140 | 0.0130 | 0.0140 | 0.0137 | 0.0130 | 0.0140 | 0.0013 | 0.0110 | identical |
| D | 8192 | 10 | 0.0130 | 0.0130 | 0.0130 | 0.0130 | 0.0130 | 0.0130 | 0.0003 | 0.0107 | identical |
| D | 65536 | 10 | 0.0110 | 0.0110 | 0.0130 | 0.0117 | 0.0110 | 0.0130 | 0.0000 | 0.0097 | identical |
