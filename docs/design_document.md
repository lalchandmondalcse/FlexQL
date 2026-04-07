# FlexQL Design Document

GitHub repository link: add your repository URL here before submission.

## 1. Introduction

FlexQL is a simplified SQL-like database driver implemented in C++17 as a client-server system. The goal of the project is to demonstrate key internal database concepts such as schema management, query execution, indexing, caching, concurrency control, and expiration-aware data handling without using external database libraries.

The implementation follows the required public API:

```c
int flexql_open(const char *host, int port, FlexQL **db);
int flexql_close(FlexQL *db);
int flexql_exec(FlexQL *db, const char *sql, int (*callback)(void*, int, char**, char**), void *arg, char **errmsg);
void flexql_free(void *ptr);
```

The client uses only these APIs, while the server performs parsing, validation, storage access, and execution.

## 2. System Architecture

FlexQL consists of two components.

### 2.1 Client

The client is an interactive terminal application. It:

- connects to the server with `flexql_open`,
- sends SQL-like commands with `flexql_exec`,
- receives results from the server,
- calls the user callback once per row returned,
- frees error messages through `flexql_free`,
- closes the connection through `flexql_close`.

### 2.2 Server

The server:

- accepts TCP client connections,
- receives SQL strings,
- parses and validates them,
- executes operations on local storage,
- returns rows or error messages to the client.

The server is multithreaded and supports multiple clients at the same time.

## 3. Networking And Communication

FlexQL uses a framed TCP protocol.

### 3.1 Message Flow

1. The client connects to the server.
2. The client sends a single SQL statement as one framed message.
3. The server processes the statement.
4. The server sends a framed response.
5. The client decodes the response and triggers the callback for each returned row.

### 3.2 Framing

Each request and response is prefixed with a 32-bit payload length in network byte order. This makes socket communication reliable and avoids partial-read ambiguity.

## 4. Supported SQL Features

The implementation supports the assignment’s required SQL-like subset.

### 4.1 CREATE TABLE

Example:

```sql
CREATE TABLE STUDENT (ID INT PRIMARY KEY, FIRST_NAME VARCHAR NOT NULL, LAST_NAME VARCHAR NOT NULL, EMAIL VARCHAR NOT NULL);
```

Behavior:

- creates schema metadata,
- creates row and index files,
- registers the table in the in-memory catalog.

### 4.2 INSERT

Examples:

```sql
INSERT INTO STUDENT VALUES (1, 'John', 'Doe', 'john@gmail.com');
INSERT INTO STUDENT VALUES (1, 'John', 'Doe', 'john@gmail.com') TTL 3600;
INSERT INTO STUDENT VALUES (1, 'John', 'Doe', 'john@gmail.com') EXPIRES AT '2026-12-31 23:59:59';
```

Behavior:

- validates value count and types,
- enforces primary-key uniqueness,
- stores expiration metadata,
- appends the row to storage,
- updates the primary index,
- invalidates cached results for the table.

### 4.3 SELECT

Examples:

```sql
SELECT * FROM STUDENT;
SELECT ID, EMAIL FROM STUDENT;
SELECT * FROM STUDENT WHERE ID = 1;
SELECT * FROM A INNER JOIN B ON A.ID = B.ID;
SELECT A.ID, B.NAME FROM A INNER JOIN B ON A.ID = B.ID WHERE A.ID = 1;
```

Supported features:

- `SELECT *`
- explicit column list
- single-condition `WHERE`
- `INNER JOIN`

### 4.4 Data Types

The parser and validator support:

- `INT`
- `DECIMAL`
- `VARCHAR`
- `DATETIME`

## 5. Parser Design

The SQL parser is hand-written because the project only needs a small SQL subset.

The parser:

1. trims and normalizes the input,
2. detects statement type,
3. extracts major clauses such as `VALUES`, `FROM`, `WHERE`, and `INNER JOIN`,
4. builds a small AST.

Main internal statement types:

- `CreateTableStatement`
- `InsertStatement`
- `SelectStatement`
- `Condition`
- `JoinClause`

This design is easier to debug and explain than a full grammar-generator solution.

## 6. Storage Design

### 6.1 Chosen Storage Model

FlexQL uses row-major storage.

Each table has:

- `data/tables/<TABLE>.schema`
- `data/tables/<TABLE>.rows`
- `data/indexes/<TABLE>.idx`

### 6.2 Row Layout

Each stored row includes:

- an expiration timestamp,
- encoded column values in schema order.

### 6.3 Why Row-Major

Row-major storage was selected because it is well suited for:

- inserts,
- row retrieval,
- simple joins,
- `SELECT *` queries.

It also keeps implementation and debugging simpler than column-major storage.

## 7. Schema Management

Each column definition stores:

- column name,
- data type,
- primary-key flag,
- not-null flag.

If the user does not explicitly define a primary key, the first column is promoted to primary key by default so the system always has a primary index.

## 8. Indexing Strategy

### 8.1 Primary Index

The implementation uses an in-memory hash map for the primary key:

- key: primary-key value,
- value: row position in the row vector.

The index is also persisted in `data/indexes/<TABLE>.idx`.

### 8.2 Why Hash Indexing

This choice was made because:

- the assignment requires primary-key performance optimization,
- the important fast path is equality lookup,
- hash indexing is simple, compact, and efficient for point queries.

### 8.3 Optimization Path

For queries such as:

```sql
SELECT * FROM STUDENT WHERE ID = 1;
```

the engine uses the primary index instead of scanning the full table.

## 9. Caching Strategy

FlexQL uses an LRU query-result cache.

Each cache entry stores:

- the output column list,
- the result rows.

Cache properties:

- key: normalized query signature,
- capacity: 128 entries,
- invalidation: table writes invalidate cache entries touching that table.

### Why LRU

LRU was chosen because it:

- is easy to implement correctly,
- improves repeated-read performance,
- behaves well for interactive query workloads.

## 10. Expiration Timestamp Handling

The assignment states that inserted rows must include expiration timestamps, but the sample usage omits them. To handle both expectations, FlexQL supports explicit expiration and a compatibility fallback.

### 10.1 Supported Expiration Syntax

- `TTL <seconds>`
- `EXPIRES AT 'YYYY-MM-DD HH:MM:SS'`

### 10.2 Internal Representation

Expiration is stored as epoch seconds in each row.

### 10.3 Query-Time Filtering

Expired rows are automatically skipped during:

- `SELECT`
- `SELECT ... WHERE`
- `INNER JOIN`

### 10.4 Compatibility Decision

If no expiration is provided, the row is stored as non-expiring. This keeps the system compatible with the assignment sample while still supporting the required expiration design.

## 11. Concurrency And Multithreading

### 11.1 Server Concurrency Model

The server creates one worker thread per accepted client connection.

### 11.2 Synchronization

Shared resources are protected using `std::shared_mutex`.

- the table catalog has a shared mutex,
- each table has a shared mutex,
- reads acquire shared locks,
- writes acquire exclusive locks.

### 11.3 Correctness

This prevents race conditions when:

- multiple clients query the same table,
- one client inserts while another reads,
- cache invalidation occurs after writes.

## 12. Query Execution Flow

Each request follows the same sequence:

1. receive SQL string,
2. parse into AST,
3. validate schema references,
4. execute storage operations,
5. build result rows or error,
6. serialize and return the response.

### 12.1 CREATE TABLE Path

- validate that the table does not already exist,
- create schema metadata,
- create row and index files,
- register the table.

### 12.2 INSERT Path

- validate table existence,
- validate column count,
- validate and normalize values,
- enforce primary-key uniqueness,
- append row,
- update primary index,
- invalidate cache.

### 12.3 SELECT Path

- check cache,
- resolve selected columns,
- optionally use primary index,
- otherwise scan visible rows,
- optionally apply join logic,
- apply where filtering,
- return rows.

## 13. Client API Behavior

### `flexql_open`

- initializes socket support,
- connects to the server,
- allocates an opaque `FlexQL` handle.

### `flexql_exec`

- sends SQL to the server,
- receives the response,
- converts rows into callback-compatible arrays,
- invokes the callback once per row.

### `flexql_close`

- closes the socket,
- frees the handle,
- cleans up socket resources.

### `flexql_free`

- frees memory allocated for returned error strings.

## 14. Project Structure

Important modules:

- `include/flexql.h`
- `src/server/main.cpp`
- `src/client/flexql_api.cpp`
- `src/client/repl.cpp`
- `src/parser/sql_parser.cpp`
- `src/storage/database.cpp`
- `src/cache/lru_cache.cpp`
- `src/common/platform.cpp`
- `tests/smoke_test.cpp`

This structure keeps the implementation modular and easy to explain.

## 15. Build And Execution

Build:

```powershell
.\scripts\build.ps1
```

Run server:

```powershell
.\bin\flexql_server.exe 9000 .\data
```

Run client:

```powershell
.\bin\flexql_client.exe 127.0.0.1 9000
```

Run smoke test:

```powershell
.\bin\smoke_test.exe
```

## 16. Verification Performed

The implementation was executed successfully in the project folder.

Verified:

- build completed successfully,
- smoke test passed,
- end-to-end server/client demo succeeded,
- rows were inserted and selected through the required API-based client.

Observed demo output:

```text
Connected to FlexQL server
flexql> Query executed successfully
flexql> Query executed successfully
flexql> Query executed successfully
flexql> ID = 1  FIRST_NAME = John  LAST_NAME = Doe  EMAIL = john@gmail.com
ID = 2  FIRST_NAME = Alice  LAST_NAME = Smith  EMAIL = alice@gmail.com
Query executed successfully
flexql> Connection closed
```

## 17. Performance Considerations

The current implementation already includes:

- primary-key indexing,
- LRU query caching,
- concurrent reads using shared locks.

For the full 10 million row evaluation target, a more optimized version could additionally use:

- binary row storage,
- page-level caching,
- batched writes,
- more advanced persistent indexing,
- a bounded worker pool,
- background compaction for expired rows.

The present design prioritizes correctness, modularity, and explainability for assignment submission.

## 18. Limitations And Tradeoffs

- The persisted index is not a disk-native B+ tree.
- The storage format is text-based rather than binary.
- The concurrency model is thread-per-connection instead of a fixed thread pool.
- Cache-key normalization is simple and can be improved further.
- Full large-dataset benchmark results are not included because the benchmark dataset and script were not available in this environment.

## 19. Conclusion

FlexQL satisfies the assignment’s main functional requirements by providing:

- a client-server SQL-like database driver,
- the required C API,
- a REPL client,
- support for `CREATE TABLE`, `INSERT`, `SELECT`, `WHERE`, and `INNER JOIN`,
- primary indexing,
- query-result caching,
- multithreaded server handling,
- expiration-aware row filtering,
- build scripts, tests, and documentation.

The implementation is complete, runnable, and suitable for coursework submission, while clearly documenting the engineering tradeoffs made in the design.
