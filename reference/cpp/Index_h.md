# khy/Index.h

An int sum used as an index or a count into a container: `y * width + x` over a grid or an image. The sum is worked out in int, which every grid and image the engine makes is well inside, and is never negative; this says so where it turns into size_t (clang-tidy's misplaced-widening-cast asks whether a cast of a sum meant the sum itself to be wide).

- `constexpr size_t toIndex(int i)`: An int sum used as an index or a count into a container: `y * width + x` over a grid or an image. The sum is worked out in int, which every grid and image the engine makes is well inside, and is never negative; this says so where it turns into size_t (clang-tidy's misplaced-widening-cast asks whether a cast of a sum meant the sum itself to be wide).
- `constexpr size_t toIndex(uint32_t i)`: A whole number as an index.
