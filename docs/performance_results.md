# Performance Results

This repository contains the complete implementation and benchmarking-ready structure, but the full 10 million row benchmark has not been executed inside this environment.

## Included Performance Features

- row-major file-backed storage
- primary-key index
- LRU query cache
- multithreaded server handling

## Recommended Benchmark Procedure

1. Build with `.\scripts\build.ps1`.
2. Start the server.
3. Use the course benchmark script or your own client harness.
4. Record:
   - total insert time
   - average and worst-case select latency
   - peak memory usage
5. Replace this file with real measured values before final submission.
