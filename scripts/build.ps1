New-Item -ItemType Directory -Force -Path "bin" | Out-Null
New-Item -ItemType Directory -Force -Path "build" | Out-Null
New-Item -ItemType Directory -Force -Path "data\\tables" | Out-Null
New-Item -ItemType Directory -Force -Path "data\\indexes" | Out-Null
New-Item -ItemType Directory -Force -Path "data\\wal" | Out-Null
New-Item -ItemType Directory -Force -Path "test_data\\tables" | Out-Null
New-Item -ItemType Directory -Force -Path "test_data\\indexes" | Out-Null

$common = @(
  "-std=c++17",
  "-O2",
  "-Wall",
  "-Wextra",
  "-static",
  "-static-libgcc",
  "-static-libstdc++",
  "-Isrc",
  "-Iinclude",
  "src/common/platform.cpp",
  "src/utils/string_utils.cpp",
  "src/cache/lru_cache.cpp",
  "src/parser/sql_parser.cpp",
  "src/storage/database.cpp"
)

g++ @common "src/server/main.cpp" -o "bin/flexql_server.exe" -lws2_32
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

g++ @common "src/client/flexql_api.cpp" "src/client/repl.cpp" -o "bin/flexql_client.exe" -lws2_32
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

g++ @common "tests/smoke_test.cpp" -o "bin/smoke_test.exe" -lws2_32
exit $LASTEXITCODE
