# Parallel Connected Component Labeling (CCL)

This project implements and analyzes various algorithms for **Connected Component Labeling (CCL)** in binary images using C and OpenMP. It was developed as part of the INF236 (Parallel Programming) course at the University of Bergen.

The goal is to efficiently group pixels into disjoint sets based on 8-connectivity, comparing a classic Union-Find approach a with modern, image-optimized parallel algorithm.

| Original Binary Image | Labeled Output (8-Connectivity) |
|:---:|:---:|
| <img src="img/1000x1000.png" width="100%"> | <img src="labeled_img/colored-1000x1000.png" width="100%"> |
| *Input: 1000x1000px Perlin noise* | *Output: Each color represents a connected component* |

## Implemented Algorithms

- **Sequential Union-Find:** A standard two-pass CCL implementation using Disjoint Set Union (DSU) with Union-by-Rank.
- **Parallel Union-Find:** A multi-threaded version of the two-pass algorithm using OpenMP, featuring atomic label capture and synchronized merging of chunk boundaries.
- **ARemSP (Sequential):** An optimized algorithm based on Rem's Algorithm, as proposed by [Gupta et al. (2014)](https://ieeexplore.ieee.org/abstract/document/6969537).
- **PARemSP (Parallel):** A state-of-the-art parallel implementation of Rem's Algorithm, utilizing the parallel merger and synchronization strategies described by [Gupta et al. (2014)](https://ieeexplore.ieee.org/abstract/document/6969537).

## Performance & Scaling

Testing was conducted on high-resolution images, including a 30,000 x 30,000 px Perlin noise map and a 40,000 x 40,000 px random noise array. 

### Speedup Analysis
The following plot demonstrates the strong scaling of the PARemSP and Parallel Union-Find implementations:

![Speedup Analysis Chart](evaluation/algorithm_performance_analysis.png)
![Speedup Analysis Chart](evaluation/speedup_analysis.png)

The performance of these algorithms is highly dependent on the input dimensions. In the original paper by [Gupta et al. (2014)](https://ieeexplore.ieee.org/abstract/document/6969537), a speedup of up to **20x** was reported. However, those results were achieved on significantly larger images. 

As observed in my experiments, the speedup grows proportionally with the size of the input image. My results directly validate the findings of [Gupta et al. (2014)](https://ieeexplore.ieee.org/abstract/document/6969537): while the 30,000 x 30,000 px image showed moderate performance gains, the speedup significantly increased on the 40,000 x 40,000 px test case, reaching a peak of **4.41x**. This trend confirms that the algorithm's parallel efficiency scales with the computational density of larger inputs.

### Key Findings:
* **PARemSP** significantly outperforms the standard Union-Find by reducing row iterations and utilizing a more efficient merging strategy.
* **Speedup:** On a 40k x 40k random noise image, the parallel implementation achieved a **speedup factor of 4.41** compared to the sequential baseline.
* **Scalability:** Speedup is highly dependent on image content (topology) and size, with performance gains peaking around 16-24 threads before communication overhead dominates.

## Compilation & Usage
The project requires a C compiler with OpenMP support (e.g. `gcc`)
```bash
# Compile PARemSP
gcc -fopenmp -lm -O3 src/PARemSP.c -o paremsp

# Run on an image
./paremsp path/to/image.png
```
Alternatively the script [`run_programs.sh`](./run_programs.sh) compiles and runs all algorithms.
```bash
# Give execution permission and run the automated test
chmod +x run_programs.sh
./run_programs.sh
```

## References
* Gupta, S., Palsetia, D., Patwary, M. M. A., Agrawal, A., & Choudhary, A. (2014, May). ["A New Parallel Algorithm for Two-Pass Connected Component Labeling"](https://ieeexplore.ieee.org/abstract/document/6969537). In 2014 IEEE International Parallel & Distributed Processing Symposium Workshops (pp. 1355-1362). IEEE. – This research served as the primary foundation for the ARemSP and PARemSP implementations.
* [Union-Find Algorithm (Union-by-Rank & Path Compression)](https://www.geeksforgeeks.org/dsa/union-by-rank-and-path-compression-in-union-find-algorithm/) – Reference for the fundamental DSU optimizations used in the baseline versions.
* [stb single-header libraries](https://github.com/nothings/stb) – High-performance public domain libraries used for image loading and writing.