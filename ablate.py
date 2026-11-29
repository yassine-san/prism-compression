import bench
bench.D = bench.ROOT / 'real_data'
bench.benchmark(['direct', 'transpose'], 3, 'real_ablation')
