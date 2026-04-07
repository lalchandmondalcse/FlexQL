# FlexQL

FlexQL is a complete C++ assignment solution for the SQL-like database driver brief. It includes:

- A multithreaded TCP server
- The required public C API in [include/flexql.h](/C:/Users/Lenovo/OneDrive/Desktop/FLexQL/include/flexql.h)
- A REPL client that uses only the API
- File-backed row-major storage
- Primary-key indexing
- Query-result LRU caching
- Expiration-aware rows
- Build scripts, smoke tests, and submission docs

## Build

```powershell
.\scripts\build.ps1
```

## Run

Server:

```powershell
.\bin\flexql_server.exe 9000 .\data
```

Client:

```powershell
.\bin\flexql_client.exe 127.0.0.1 9000
```

## Example

```sql
CREATE TABLE STUDENT (ID INT PRIMARY KEY, FIRST_NAME VARCHAR NOT NULL, LAST_NAME VARCHAR NOT NULL, EMAIL VARCHAR NOT NULL);
INSERT INTO STUDENT VALUES (1, 'John', 'Doe', 'john@gmail.com') TTL 3600;
INSERT INTO STUDENT VALUES (2, 'Alice', 'Smith', 'alice@gmail.com') TTL 3600;
SELECT * FROM STUDENT;
```

## Expiration Assumption

The assignment prose says every inserted row must include an expiration timestamp, but the sample API usage omits it. This solution supports:

- `TTL <seconds>`
- `EXPIRES AT 'YYYY-MM-DD HH:MM:SS'`

If omitted, rows are stored as non-expiring so the sample queries still work.

See [docs/design_document.md](/C:/Users/Lenovo/OneDrive/Desktop/FLexQL/docs/design_document.md) and [docs/compilation_and_execution.md](/C:/Users/Lenovo/OneDrive/Desktop/FLexQL/docs/compilation_and_execution.md).
