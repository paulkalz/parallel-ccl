#!/bin/bash

RUNS=3
IMAGE="./img/30kx30k.png"

echo "compiling"
gcc -fopenmp -lm -O3 src/sequential_ccl.c -o sequential_ccl
gcc -fopenmp -lm -O3 src/parallel_ccl.c -o parallel_ccl

gcc -fopenmp -lm -O3 src/ARemSP.c -o aremsp
gcc -fopenmp -lm -O3 src/PARemSP.c -o paremsp

#echo ""
echo "Running algorithms on $IMAGE"
echo "================================="

run_program () {
    PROG=$1
    BEST_TIME=999999
    ALL_CORRECT=true

    for ((i=1; i<=RUNS; i++))
    do
        OUTPUT=$(./$PROG $IMAGE)

        TIME=$(echo "$OUTPUT" | grep "Execution time" | awk '{print $3}')

        if (( $(echo "$TIME < $BEST_TIME" | bc -l) )); then
            BEST_TIME=$TIME
        fi

        if echo "$OUTPUT" | grep -q "incorrect"; then
            ALL_CORRECT=false
        fi
    done

    if $ALL_CORRECT; then
        STATUS="correct"
    else
        STATUS="incorrect"
    fi

    echo "$PROG → $STATUS | best time: $BEST_TIME s"

}

run_program sequential_ccl
run_program parallel_ccl
run_program aremsp
run_program paremsp

echo "================================="
echo "Done"