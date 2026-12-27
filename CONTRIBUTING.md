# Contributing

## Setup

```bash
cmake -S . -B build -DBUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build
```

## Code style

- C++17, clang-format friendly
- No comments unless asked (keep code self-documenting)
- Match existing naming: `dns::` namespace, PascalCase types, snake_case functions

## Submitting

1. Fork the repo
2. Create a feature branch
3. Add tests for new behavior
4. Open a pull request

## License

MIT — contributions are licensed under the same terms.
