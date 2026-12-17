# C++ code style

Applies to `Source/`. Existing code that breaks a rule is fixed when touched.

## 1. `auto`

Declare local variables with `auto` wherever possible.

- Keep the explicit type for types of guaranteed width: `int8`, `int16`, `int32`, `int64`, `uint8`, `uint16`, `uint32`, `uint64`, `uint32_t` and the like.
- Only in `.cpp` files, not in headers.
- `auto` must deduce exactly the type that was written. Keep the explicit type when the initializer has another type (conversion to a base class, `double` to `float`, `TEXT("...")` to `FString`, `UClass*` to `TSubclassOf<>`, `TObjectPtr<>` to a raw pointer, `MakeShared` to `TSharedPtr<>`, bit references and other proxies) and when there is no initializer.
- Keep `const`, `&` and `*`: `const auto* Tile = ...`, `auto& Entry = ...`.

## 2. One-line and multi-line `if` / `for`

If an `if` or `for` fits on one line and can go without braces, write it that way.

```cpp
if (A) CallSomeFn();      // good

if (A)
{
	CallSomeFn();         // bad
}
```

- A `for` whose body is an `if` may be written on one line, with no braces between them: `for (auto* X : Items) if (X) X->Reset();`
- A statement with a body of more than one line is multi-line: it gets braces and is not written on one line.
- Every `if` with an `else` is multi-line: braces on all branches, not on one line.
- One line means at most 120 columns, counting a tab as 4.

## 3. Return early

Keep the braces of `if` and `for` as short as possible. Prefer an early `return` (or `continue` in a loop) to wrapping the rest of a function in an `if`.

```cpp
// bad
void TryToMove(int32 X, int32 Y)
{
	if (IsReachable(X, Y))
	{
		const auto Cost = GetCost(X, Y);
		UseMovePoints(Cost);
	}
}

// good
void TryToMove(int32 X, int32 Y)
{
	if (!IsReachable(X, Y)) return;

	const auto Cost = GetCost(X, Y);
	UseMovePoints(Cost);
}
```

## 4. Const correctness

- A member function that does not change the object is `const`.
- A reference or pointer parameter that is only read is `const`: `const FVector& InLocation`, `const UCropType* InCrop`.
- A parameter passed by value (`int32`, `float`, `bool`, enums and the like) is not `const`: `int32 InCount`.
- A local pointer or reference that is only read through is `const`: `const auto* Tile = ...`, `const auto& Entry : Entries`.
- `const` goes to the left of the type.

## 5. No magic numbers

A number with a meaning gets a name. Make it a `static inline constexpr` constant, or the closest form the place allows:

| Where it is used | Declaration |
| --- | --- |
| A class or struct | `static inline constexpr float MaxReach = 250.f;` |
| A namespace in a header | `inline constexpr float MaxReach = 250.f;` |
| A `.cpp` file, outside a class | `constexpr float MaxReach = 250.f;` in the file's namespace |
| One function only | `constexpr float MaxReach = 250.f;` inside the function |

```cpp
if (Distance > 250.f) return;        // bad

if (Distance > MaxReach) return;     // good
```

These are not magic numbers and stay as they are:

- `0`, `1` and `-1`.
- Constants that are part of a formula: `0.5f` for a half or a centre, `2.f` in `2.f * PI * Radius`, `100` for percent.
- Array indices and vector component numbers, enum values and bit shifts.
- The value that initializes a named variable, member or constant.
- Expected values and inputs in specs.

Unity builds put several `.cpp` files together, so a constant at file scope needs a name no other file uses there.

## 6. Unreal conventions

Epic's C++ coding standard applies where the rules above say nothing: type prefixes (`U`, `A`, `F`, `E`, `I`, `T`, `b` for bools), PascalCase names, braces on their own lines, tabs of 4, `.generated.h` as the last include.

## Restyling existing code

A style change never changes behaviour. Leave a statement as it is when rewriting it could: code that must still run after the `if`, a `switch` case, a dangling `else`, preprocessor blocks, or a macro whose expansion is more than one statement.
