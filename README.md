# Board-Size-Agnostic Leaper Tours: Evolving Finite-State Controllers for the Knight and a Compound Leaper

This repository holds the source code along with the chromosome files that are used in the paper. The code was first run on an Apple M1 Macbook Air, but after it required more power, it is moved to a much newer and faster AMD Ryzen AI 7 350 processor with 8 cores and 16 threads. Therefore, not all parts can be generated at once. Detailed descriptions are given below. 

The paper is about a genetic algorithm that evolves finite-state controllers that observe only which of their eight moves are legal and can come up with an open knight's tour. These controllers are trained on boards N = 5 to N = 20 and then tested on larger boards, from N = 21 and N = 100. 

Along with the regular chess knight, the paper also uses a compound leaper which combines {0,3}-leaper and {2,2}-leaper. Leapers are generalized knights. 

The source code is written in C and requires OpenMP so that multiple cores can run in parallel. Genetic algorithms are a natural fit to this. Since the code was run on Apple and WSL on Windows, the Makefile picks the right one on the system. Some POSIX tools, such as awk, sort, xargs, are also required. This is not tried on a Windows system with Windows/DOS tools. Some of these could be installed using brew, if they are not in your regular distribution repositories. 

I have also provided some of the python files that survived the process. These files use numpy and scipy for the statistical comparisons. 

Here's a list of files. 
 * rawmask_ga.c, rawmask_common.h: These are the main genetic algorithm files with move-mask controllers. 
 * rawmask_replay.c: This runs a given chromosome from every starting square on an NxN board. Used for testing from N=21 to N=100. 
 * rawmask_peel.c: Used for checking whether a walk first fills a frame and then replays the walk of a smaller board. 
 * canonical_ga*.c, *_mask_lookup.h: Notice the star in the name of the files. This was the initial approach where the move masks were reduced by equivalence classes. 
 * warnsdorff*.c: These are the Warnsdorff implementation for the leaper. There is a closed version, an open version, and two more variants for the ablations in the paper. 

These C programs are driven by bash scripts. They also need some seeds to be reproduced. The seeds are incremented by 1 for each batch, so once you know the first seed for a batch, the rest can be run by incrementing the seed by 1. There are batches, because the paper has went through several phases. These experiments are costly, taking 18 (canonical) to 34 (move-mask) hours. So the batches have different seeds. Let's go over the bash scripts first. 

 * run_rawmask_experiments.sh: This script trains and tests a matrix of move-mask configurations. The settings are env variables in the header of the script. This run takes around 34 hours on the Ryzen. The results are also given in the results directory of this repository if you don't want to run them on your own. 
 * merge_rawmask_results.sh: Since there were several batches, this script combined the results as they were completed. 
 * run_rawmask_alpha_experiments.sh, run_canonical_experiments.sh, run_ablation.sh: These are several ablation runs. The canonical version, which used to be the canonical before move-masks, also had some. If you want to run them, you can use these scripts, or you can reconfigure the original scripts. 
 * Python files: These are the statistical tests. 

The seeds directory contains all the seeds for all the runs in the paper. There is a main_matrix.sh file provided in the reproduce directory that runs the seeds to reproduce the main matrix results. It has a `run_batch` function that runs the `run_rawmask_experiments.sh` file. To list the seeds here on the README file, here is that part: 

``` 
run_batch "1"   198288159
run_batch "2"   899038054
run_batch "4 8" 674345591
run_batch "16"  706343463
```

A single run can also be retrained directly, if needed, instead of running the 34 hour job. 

    ./rawmask_ga 500 1000 2 5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20 knight warnsdorf 899038120

The trained chromosomes are in the results directory. 

 * results/main_matrix/ has 400 chromosomes for the main results
 * results/alpha_sweep/ has the chromosomes trained for the alpha variable sweep. 
 * results/symmetry_reduced/ has the results for the *canonical.c files. 
 * results/single_size_N20/ has the results for training using only a single size, rather than N = 5 to N = 20

The results directories have additional files, such as training.csv, results.csv, etc. which contain useful information, such as running time or the seed used, about the run. Some files are provided under the reproduce directory to reproduce the results in the paper. 

The chromosomes are simple text files. The format starts with a simple header followed by chromosome values.

    piece knight
    states 2
    masks 256
    mode warnsdorf
    initial_state 1
    <state> <mask> <action> <next_state>     (S x 256 lines)

## License

Source code: MIT, see [LICENSE](LICENSE).
Chromosome text files: CC-BY-4.0

## Citation

If you use this code or the trained controllers, please cite the paper; the
metadata is in [CITATION.cff](CITATION.cff).
