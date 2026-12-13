// String format function
// Usage: format("Hello, {0}! You are {1} years old.", name, age)

fn format(template: str, args: ...) -> str {
    // Simple implementation - replace {0}, {1}, etc. with args
    // This is a placeholder - actual implementation would be in runtime
    return template;
}

// Examples:
let name = "Мир";
let version = 1.0;

// Simple format
print(format("Привет, {0}!", name));
print(format("Версия {0}", to_string(version)));
print(format("{0} + {1} = {2}", "2", "2", "4"));
