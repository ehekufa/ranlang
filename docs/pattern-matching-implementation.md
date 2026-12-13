# Pattern Matching Implementation Plan

## Overview

Реализация pattern matching для Ran требует изменений в нескольких компонентах компилятора:
1. Lexer (токенизация `match` ключевого слова)
2. Parser (парсинг match expressions)
3. AST (представление patterns)
4. Codegen (генерация кода)

## Step 1: Lexer Changes

### Добавить ключевое слово `match`

**Файл:** `compiler/lexer.rn`

```ran
// Добавить в список ключевых слов
// match => KEYWORD_MATCH

// Токены:
// - match (ключевое слово)
// - { (открытие блока)
// - } (закрытие блока)
// - => (стрелка)
// - _ (wildcard)
// - | (альтернатива, опционально)
```

### Пример токенизации:
```
match x {
    0 => "ноль",
    _ => "другое"
}

Токены:
- KEYWORD(match)
- IDENT(x)
- LBRACE({)
- INT(0)
- ARROW(=>)
- STRING("ноль")
- COMMA(,)
- UNDERSCORE(_)
- ARROW(=>)
- STRING("другое")
- RBRACE(})
```

## Step 2: Parser Changes

### AST узлы для Pattern Matching

**Файл:** `compiler/parser.rn`

```ran
// Новый AST узел для match expression
struct MatchExpr {
    subject: Expr,        // Выражение, которое матчим
    arms: [MatchArm],     // Ветви match
}

struct MatchArm {
    pattern: Pattern,     // Паттерн
    guard: Expr?,         // Опциональное условие (if)
    body: Expr,           // Тело ветви
}

// Типы паттернов
enum Pattern {
    Literal(Literal),           // 0, "string", true
    Identifier(str),            // x, name
    Wildcard,                   // _
    Constructor(str, [Pattern]), // Circle(r), Some(x)
    Tuple([Pattern]),           // (x, y)
    Array([Pattern], Pattern?), // [a, b, ...rest]
    Or([Pattern]),              // A | B | C
}
```

### Парсинг match expression

```ran
fn parse_match() -> MatchExpr {
    // Ожидаем: match <expr> { <arms> }
    expect(KEYWORD_MATCH);
    let subject = parse_expression();
    expect(LBRACE);
    
    let arms = [];
    while (peek() != RBRACE) {
        let arm = parse_match_arm();
        arms.push(arm);
        if (peek() == COMMA) {
            advance(); // Пропускаем запятую
        }
    }
    
    expect(RBRACE);
    return MatchExpr { subject, arms };
}

fn parse_match_arm() -> MatchArm {
    let pattern = parse_pattern();
    let guard = None;
    
    // Проверяем на guard (if условие)
    if (peek() == KEYWORD_IF) {
        advance();
        guard = Some(parse_expression());
    }
    
    expect(ARROW);
    let body = parse_expression();
    
    return MatchArm { pattern, guard, body };
}
```

## Step 3: Code Generation

### Стратегия генерации кода

Для простого match без guards:

```ran
match x {
    0 => "ноль",
    1 => "один",
    _ => "другое"
}

// Генерируется в:
if (x == 0) {
    "ноль"
} else if (x == 1) {
    "один"
} else {
    "другое"
}
```

### Для match с enum constructor patterns:

```ran
match shape {
    Circle(r) => 3.14 * r * r,
    Rectangle(w, h) => w * h
}

// Генерируется в:
if (shape.tag == SHAPE_CIRCLE) {
    let r = shape.data[0];
    3.14 * r * r
} else if (shape.tag == SHAPE_RECTANGLE) {
    let w = shape.data[0];
    let h = shape.data[1];
    w * h
}
```

### Оптимизации

1. **Switch statement** для простых cases
2. **Decision trees** для сложных паттернов
3. **Exhaustiveness checking** - проверка, что все случаи покрыты

## Step 4: Type Checking

### Проверка exhaustiveness

```ran
enum Color {
    Red,
    Green,
    Blue
}

match color {
    Red => "красный",
    Green => "зелёный"
    // Ошибка: не покрыт Blue!
}
```

### Type narrowing

```ran
match result {
    Ok(value) => {
        // Здесь value имеет тип T (из Result<T, E>)
        use_value(value);
    },
    Err(error) => {
        // Здесь error имеет тип E
        handle_error(error);
    }
}
```

## Implementation Order

1. **Week 1: Basic Pattern Matching**
   - Literal patterns (числа, строки)
   - Wildcard pattern (_)
   - Identifier binding (let x = ...)
   - Simple code generation (if-else chains)

2. **Week 2: Constructor Patterns**
   - Enum support
   - Constructor patterns (Circle(r))
   - Nested patterns
   - Exhaustiveness checking (базовый)

3. **Week 3: Advanced Features**
   - Guards (if conditions)
   - Tuple patterns
   - Array patterns with rest
   - Or patterns (A | B)

4. **Week 4: Optimization & Polish**
   - Switch optimization
   - Better error messages
   - Documentation
   - Examples

## Testing Strategy

### Unit Tests
```ran
// tests/pattern_matching_test.rn

fn test_literal_patterns() {
    let result = match 42 {
        0 => "zero",
        42 => "forty-two",
        _ => "other"
    };
    assert(result == "forty-two");
}

fn test_wildcard_pattern() {
    let result = match 100 {
        0 => "zero",
        _ => "other"
    };
    assert(result == "other");
}

fn test_identifier_binding() {
    let result = match 5 {
        x if x < 10 => "small: " ++ to_string(x),
        x => "large: " ++ to_string(x)
    };
    assert(result == "small: 5");
}
```

## Challenges

1. **Exhaustiveness checking** - сложно для сложных паттернов
2. **Performance** - неэффективный код для многих cases
3. **Error messages** - понятные сообщения об ошибках
4. **Interaction with other features** - generics, closures

## Success Criteria

- [ ] Basic match expressions работают
- [ ] Literal patterns поддерживаются
- [ ] Wildcard pattern работает
- [ ] Identifier binding работает
- [ ] Constructor patterns для enums
- [ ] Guards (if conditions) работают
- [ ] Exhaustiveness checking (базовый)
- [ ] Все тесты проходят
- [ ] Документация написана

## Resources

- Rust pattern matching: https://doc.rust-lang.org/book/ch18-00-patterns.html
- OCaml pattern matching: https://ocaml.org/learn/tutorials/data_types_and_matching.html
- Haskell pattern matching: https://www.haskell.org/tutorial/patterns.html
