# Ran floating-point, math, and time

This milestone adds native `f64` scalar values to the Ran lexer, type checker, IR, and C11 runtime. Decimal and exponent literals are supported (`0.25`, `1e-3`); arithmetic, comparisons, assignment, function parameters/returns, struct fields, and `print` work without fixed-point scaling.

```rn
import "math";
import "time";

fn length(x: f64, y: f64) -> f64 {
    return sqrt(x * x + y * y);
}

fn main() {
    let distance = length(3.0, 4.0);
    print(distance); // 5
    let start = now_ms();
    print(delta_seconds(start) >= 0.0);
}
```

## APIs

- `import "math";`: `sin(f64)`, `cos(f64)`, `sqrt(f64)`, `atan2(y, x)`, `abs_f64(f64)`, and `rand() -> f64` in `[0, 1)`.
- `import "time";`: `now_ms() -> i64` returns monotonic milliseconds since the timer's first use; `elapsed_ms(start_ms) -> i64` returns elapsed milliseconds; `delta_seconds(start_ms) -> f64` returns elapsed seconds.

No implicit conversions are performed between `i64` and `f64`. `f32` is not implemented. `rand` is a non-cryptographic PRNG and must not be used for security-sensitive values.

**Backend status:** the Singularity C11 path supports these intrinsics. The
native suite covers them in `backend_f64.rn`, `backend_math_time.rn`,
`float_math.rn` and `bootstrap_time.rn`.
