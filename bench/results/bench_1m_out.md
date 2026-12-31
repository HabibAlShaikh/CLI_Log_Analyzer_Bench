| Command | Mean Wall Time [ms] | Change | Factor |
|:---|---:|---:|:---|
| `orig-cpp (-O0)` | 349.6 ± 4.1 |  |  |
| `orig-cpp (-O3)` | 163.7 ± 3.5 | -53.2% | (2.1x faster) |
| `cpp-extreme (1T)` | 32.8 ± 1.4 | -90.6% | (10.7x faster) |
| `rust-extreme (1T)` | 28.4 ± 1.5 | -91.9% | (12.3x faster) |
| `blood-extreme (1T)` | 33.8 ± 1.2 | -90.3% | (10.3x faster) |
| `cpp-extreme (12T)` | 13.4 ± 0.5 | -96.2% | (26.2x faster) |
| `rust-extreme (12T)` | 12.6 ± 0.7 | -96.4% | (27.8x faster) |
| `blood-extreme (12T)` | 13.9 ± 1.0 | -96.0% | (25.2x faster) |
