# `.rnc` — optional Ran source extensions

Use `.rnc` for small source libraries. A normal `.rn` program opts in with
`import "include/vec2.rnc";`. Singularity checks the imported source and emits
one native C11 translation unit as usual. An `.rnc` file is not a program
entry point, a binary plug-in, or a dependency on C++.

## Value classes

In `include/vec2.rnc`:

```ran
class Vec2 { x: i64, y: i64 }

fn Vec2::new(x: i64, y: i64) -> Vec2 {
    return Vec2 { x: x, y: y };
}

fn Vec2::length_squared(self: Vec2) -> i64 {
    return self.x * self.x + self.y * self.y;
}
```

In `main.rn`:

```ran
import "include/vec2.rnc";

fn main() {
    let point = Vec2::new(3, 4);
    print(Vec2::length_squared(point)); // 25
}
```

- `class` and definitions of `Type::name` are available only in `.rnc` files.
  A program can construct, copy, pass, and return imported class values.
  Fields are public and follow the ordinary `let`/`let mut` rules.
- A class can contain `i64`, `bool`, `f64`, and previously declared value
  classes. Fields are stored inline. Class values lower to C structs;
  copying them does not allocate or touch a reference count. Regular Ran
  arrays keep their existing memory rules.
- Methods are ordinary **statically resolved** functions scoped to a class.
  `self` is an explicit argument passed by value, not a special keyword or
  an implicit pointer. `new` and other names have no special behavior. There
  is no inheritance, virtual dispatch, overloads, or automatic destructor.
- Imports use the existing source-path rules and dependency order. Class
  names are project-wide; method names belong to their class. This version
  does not define a binary ABI for value classes or a package manager.

Run the [complete example](../examples/rnc_project) with
`./singularity run examples/rnc_project`. You can also use the SDK copy
without moving files: `import "std:vec2";`. See the [SDK library](stdlib.md).
