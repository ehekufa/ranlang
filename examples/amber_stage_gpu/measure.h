#ifndef RAN_AMBER_DEMO_MEASURE_H
#define RAN_AMBER_DEMO_MEASURE_H

#include <stdbool.h>
#include <stdint.h>

enum { max_measurements = 1000 };
typedef enum {
    prep_a, prep_b, queue_a, queue_b, activate_b, activate_a,
    frame_first_a, frame_b, frame_return_a, metric_count
} metric;

typedef struct {
    uint64_t elapsed[metric_count]; /* Nanoseconds. */
    bool clock_failed;
} measurement;

/* A NULL sample disables the clock entirely on the normal smoke-test path. */
uint64_t measure_tick(measurement *sample);
uint64_t measure_record(measurement *sample, metric kind, uint64_t start);
/* count must be in [1, max_measurements]. */
void measure_report(const measurement *samples, unsigned count);

#endif
