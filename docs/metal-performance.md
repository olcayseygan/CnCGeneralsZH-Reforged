# Measuring the Metal renderer

These opt-in benchmarks use synthetic textures and geometry. The draw benchmark measures CPU time spent recording draws. The mip benchmark measures changing one texture level and reports the bytes staged for upload. Both also report wall time through GPU completion and verify rendered or uploaded pixels.

```sh
cmake --build build-mac --target sdl_draw_bench sdl_mip_bench
SDL_VIDEO_DRIVER=dummy ZH_SDL_GPU_METAL_WINDOWLESS=1 \
  ./build-mac/sdl_draw_bench --mode engine --lights 4 --draws 1024 --frames 300 --warmup 60
SDL_VIDEO_DRIVER=dummy ZH_SDL_GPU_METAL_WINDOWLESS=1 \
  ./build-mac/sdl_mip_bench --size 2048 --level 6 --frames 120 --warmup 30
```

Use `--mode fixed` for the fixed-function draw workload and `--level 0` for a base-level update. Run on an idle Mac with GPU validation disabled for timing. These workloads measure the renderer in isolation from a match.

To compare compatible renderer revisions with the same benchmark object, save `libposixd3d9.a` from the baseline Ninja build. The saved archive must use the same architecture, headers and compatible renderer class layouts as the candidate build.

```sh
python3 GeneralsMD/Code/Tools/relink-render-bench.py \
  --build build-mac --target sdl_mip_bench \
  --archive /tmp/baseline-libposixd3d9.a --output /tmp/mip-baseline
python3 GeneralsMD/Code/Tools/compare-render-bench.py \
  --baseline /tmp/mip-baseline --candidate build-mac/sdl_mip_bench \
  --output /tmp/mip-comparison.json --repeats 9 -- \
  --size 2048 --level 6 --frames 120 --warmup 30
```

The comparison alternates which executable runs first and requires matching checksums and renderer backends.
