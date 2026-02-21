# Artefact for Revisiting the Combination of Static Analysis Error Traces and Dynamic Symbolic Execution
## Source Data and Rapid Reproduction

In this section, we describe the source of the experimental data used in this paper, as well as the scripts that can be executed to quickly reproduce the figures presented in our work.

One of the benchmark used in this paper is the bug-injected `Coreutils` manually constructed by the original paper. 

`injected_bugs_benchmarks_results.zip` contains all the experimental results obtained by running six configurations ([Ignore, Try, Require] * [Default, Targeted]) with five random seeds (5489, 1248143, 7370004, 8994709 and 16344363) on the bug-injected `Coreutils`.

`origin.zip` includes the results of running the original paper’s tool under our experimental environment.

Since the execution of `KLEE` generates numerous `ktest` test cases, we extract the critical `info`, `messages.txt`, and potentially existing `*.ptr.err` and `*.free.err` files for convenience.

Our experiments were performed in Docker containers running Ubuntu 20.04 on a set of homogeneous machines
with Intel Core i9-14900K CPUs at 6 GHz and 188 GiB of RAM. We used CSA v.11.0.1 [2], and a fork of KLEE branched
from Git revision 04f5031c, configured to use LLVM 11.0.1 [28] and Z3 4.8.8 [ 17] as a constraint solver. The version of our software is the same as that adopted by the original tool.

`sv-benchmarks_filter.zip` includes the benchmarks from `SV-Benchmarks` that have been filtered and integrated by us.

`sv-benchmarks_results_all.zip` contains the `KLEE` execution results on the samples that can generate Clang Static Analyzer reports and be successfully instrumented.

The correspondence between the figures in this paper and the scripts used to generate them is presented below. Note that you may need to modify the absolute paths in the scripts. You need to first run `overview_excel_1_14.py` to obtain the overall result table.

- Fig. 2. Total analysis time for KLEE for the injected bugs across all instrumentation strategies and search heuristics under different seeds. Numbers of bugs detected are shown above each error. (CSA only) ------ `overview_auto.py`
- Fig. 3. Elapsed time for finding common bugs in require-default mode and ignore-default mode ------ `overview_common_bugs_auto.py`
- Fig. 4. Elapsed time of Require mode \& Ignore mode (default searcher) ------ `scatter_plot_all_seed.py`
- Fig. 6. Trace Divergence Analysis ------ `overview_trace_divergence_all.py`
- Fig. 7. Elapsed Time and Number of Bugs under Six Configurations on SV-Benchmarks (Filtered) ------ `overview_sv-benchmarks_all.py` (data are from sv-benchmarks_results.py)
- Table 3. Experimental Statistics of Verification Task Sets Benchmarks ------ `count_bug_cases_sv_b.py`




## Full Reproduction
In this section, we provide complete reproduction procedures for researchers to run and re-evaluate our tool in their own environments.

Since the artifact of the original paper is sufficiently detailed, we generally follow its experimental pipeline. [Artefact for Combining Static Analysis Error Traces with Dynamic Symbolic Execution (Experience Paper)](https://srg.doc.ic.ac.uk/projects/klee-sa/artifact.html)

To run our tool, please first download and execute the Docker image provided by them.

```bash
docker run -it --ulimit nofile=1000000:1000000 klee-sa/artefact /bin/bash
```

Then copy a copy of the code from our code repository.

```bash
git clone https://github.com/xyh777/klee_src_top_TOSEM.git
```

Next, back up the original tool and replace it with our version of the tool.

```bash
mv /project/src/klee-src-top /project/src/klee-src-top_bk
mv [klee_src_top_TOSEM] /project/src
cd /project/src && mv /project/src/[klee_src_top_TOSEM]  /project/src/klee-src-top
```

Additionally, replace `/project/src/instrumentation/Instrumentation.cpp` with the `Instrumentation.cpp ` file from our package (remember to back up the original file first). Replace `/project/html-parser/html_parser.py` with the `html_parser.py` from our package.

Then compile the code.

```bash
cd /project/src/klee-build-top && make && make install
cd /project/src/instrumentation/build && make && make install
```

### For SV-Benchmarks

We provide the steps we performed on `SV-Benchmarks` for researchers to reference, aiming to explore the potential of this suite in evaluating static analysis and symbolic execution.

We also provide the corresponding reference scripts in the `sv-benchmarks_filter.zip` file.

First, we attempt to generate reports for each benchmark using Clang Static Analyzer, with the core command as follows (refer to `csa_scan.sh`): 

```bash
find $dir -name "*.c" | while read -r file; do
        scan-build  -enable-checker core.NullDereference -enable-checker unix.Malloc -o $dir/csa_results/${file%.c*} clang -c "$file"
done
```

We then parse the generated reports (refer to `html-parser-all.sh`).

```bash
html_parser.py "$html_file" > "$output_file"
```

Then we instrument and compile the source code (refer to `instr_compile_all.sh`).

```bash
instrumentation ./${a_name}_${file_id}.c "$csa_file" 5 -- -w -I/project/root/lib/clang/11.0.0/include

clang -emit-llvm -fno-discard-value-names -Wall -Wextra -g -O1 \
              -Xclang -disable-llvm-passes -D__NO_STRING_INLINES \
              -D_FORTIFY_SOURCE=0 -DEXTERNAL -U__OPTIMIZE__ \
              -I /project/root-top/include \
              -I /project/src/klee-src-top/include \
              -w -c ${a_name}_${file_id}.c -o "${a_name}_${file_id}_${error_loc}.bc" || { echo "clang 失败"; continue; }
```

Finally, we can run the compiled .bc files on the symbolic execution tool. We provide scripts that generate the execution scripts (refer to `generate_run_slow.sh` and `generate_run_fast.sh`).

