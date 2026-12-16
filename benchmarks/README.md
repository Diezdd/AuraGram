# AuraGram Benchmarks

Reproducible C++20 microbenchmarks covering:
1. Cold start (`TelegramClient` + `SqliteSession` initialization)
2. TL binary serialization (`api::message` with entities)
3. TL binary deserialization (`api::deserialize_as<api::message>`)
4. MTProto 2.0 packet framing (`msg_key` KDF + SHA-256 + AES-256-IGE)

## Build & Run

```bash
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release -DAURAGRAM_BUILD_BENCHMARKS=ON
cmake --build build --target auragram_bench -j4
./build/auragram_bench
```

For a quick CI sanity check:
```bash
./build/auragram_bench --smoke
```
