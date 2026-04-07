# Compilation And Execution Instructions

## Build

```powershell
.\scripts\build.ps1
```

Generated binaries:

- `bin/flexql_server.exe`
- `bin/flexql_client.exe`
- `bin/smoke_test.exe`

## Start The Server

```powershell
.\bin\flexql_server.exe 9000 .\data
```

## Start The Client

```powershell
.\bin\flexql_client.exe 127.0.0.1 9000
```

## Run The Smoke Test

```powershell
.\bin\smoke_test.exe
```

## Run The Demo Script

```powershell
.\scripts\run_demo.ps1
```
