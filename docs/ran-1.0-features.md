# Ran 1.0 feature status

This page records what the compiler in this checkout currently accepts, not aspirational syntax from the design notes. The runnable, single-file example is [`examples/ran_1_0_showcase.rn`](../examples/ran_1_0_showcase.rn).

## Verified in the current SDK

### Match expressions and payload enums

The compiler accepts match expressions, literal and wildcard patterns, payload-enum constructor patterns, and nested match expressions. See [`examples/bootstrap_match.rn`](../examples/bootstrap_match.rn).

```ran
enum Reading { Sample(i64), Missing, }

let reading = Reading::Sample(4);
let score = match reading {
    Reading::Sample(value) => value,
    Reading::Missing => 0,
};
```

### Nullable values, optional access, and `??`

Nullable annotations (`T?`), `null`, lazy null coalescing, safe string-byte-length access, safe array indexing, and supported optional struct-field chains are implemented. See [`examples/bootstrap_null_coalesce.rn`](../examples/bootstrap_null_coalesce.rn) and [`docs/optional-chaining.md`](optional-chaining.md) for its limits.

```ran
struct Profile { title: str, }
struct User { age: i64, profile: Profile?, }

let user: User? = null;
let title = user?.profile?.title ?? "no profile";
let count = user?.age ?? 0;
```

## Not implemented in the current compiler

The following are design/roadmap items, not supported features in this checkout. Their old snippets remain in design documents for discussion, but should not be treated as runnable Ran code:

- Triple-quoted multiline strings (`"""..."""`)
- String concatenation with `++` and string interpolation
- Tuple, array, and struct destructuring
- Generic functions / general-purpose generics
- Async/await
- A standard-library `Result` / `Option` implementation

The checks that established this status were run with the SDK built from this checkout: the match, optional-value, and showcase examples pass `singularity check`; the existing triple-quoted-string and `++` examples are rejected by the current compiler.
