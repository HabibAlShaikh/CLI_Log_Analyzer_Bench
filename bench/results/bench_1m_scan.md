| Command | Mean Wall Time [ms] | Change | Factor |
|:---|---:|---:|:---|
| `orig-cpp (-O0)` | 261.7 ± 3.6 |  |  |
| `orig-cpp (-O3)` | 60.4 ± 2.9 | -76.9% | (4.3x faster) |
| `cpp-extreme (1T)` | 21.7 ± 1.6 | -91.7% | (12.0x faster) |
| `rust-extreme (1T)` | 22.5 ± 1.3 | -91.4% | (11.6x faster) |
| `blood-extreme (1T)` | 25.4 ± 1.3 | -90.3% | (10.3x faster) |
| `cpp-extreme (12T)` | 8.7 ± 0.5 | -96.7% | (30.2x faster) |
| `rust-extreme (12T)` | 7.8 ± 0.6 | -97.0% | (33.6x faster) |
| `blood-extreme (12T)` | 8.7 ± 0.5 | -96.7% | (30.0x faster) |
