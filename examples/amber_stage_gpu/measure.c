#define _POSIX_C_SOURCE 200809L
#include "measure.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

uint64_t measure_tick(measurement *sample) {
    if (!sample) return 0;
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        sample->clock_failed = true;
        return 0;
    }
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) + (uint64_t)now.tv_nsec;
}

uint64_t measure_record(measurement *sample, metric kind, uint64_t start) {
    if (!sample) return 0;
    const uint64_t end = measure_tick(sample);
    if (end < start) sample->clock_failed = true;
    if (!sample->clock_failed) sample->elapsed[kind] = end - start;
    return end;
}

static int compare_ticks(const void *a, const void *b) {
    const uint64_t left = *(const uint64_t *)a, right = *(const uint64_t *)b;
    return (left > right) - (left < right);
}

void measure_report(const measurement *samples, unsigned count) {
    static const char *const labels[] = {
        [prep_a] = "A prepare + record", [prep_b] = "B prepare + record",
        [queue_a] = "A upload submit + wait", [queue_b] = "B upload submit + wait",
        [activate_b] = "cached switch to B", [activate_a] = "cached return to A",
        [frame_first_a] = "first A frame + readback", [frame_b] = "B frame + readback",
        [frame_return_a] = "return A frame + readback",
    };
    uint64_t ordered[max_measurements];
    const unsigned p95_index = (95 * count + 99) / 100 - 1;
    printf("Amber Stage timings: %u samples per row, host elapsed microseconds\n", count);
    printf("%-29s %12s %12s\n", "phase", "median (us)", "p95 (us)");
    for (unsigned item = 0; item < metric_count; ++item) {
        for (unsigned i = 0; i < count; ++i) ordered[i] = samples[i].elapsed[item];
        qsort(ordered, count, sizeof *ordered, compare_ticks);
        const double median_us = ((double)ordered[(count - 1) / 2] + (double)ordered[count / 2]) / 2000.0;
        printf("%-29s %12.3f %12.3f\n", labels[item], median_us, (double)ordered[p95_index] / 1000.0);
    }
}
