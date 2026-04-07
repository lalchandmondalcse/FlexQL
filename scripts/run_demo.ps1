& "$PSScriptRoot\\build.ps1"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$server = Start-Process -FilePath "$PSScriptRoot\\..\\bin\\flexql_server.exe" -ArgumentList "9000", "$PSScriptRoot\\..\\data" -PassThru
Start-Sleep -Seconds 2

@'
CREATE TABLE STUDENT (ID INT PRIMARY KEY, FIRST_NAME VARCHAR NOT NULL, LAST_NAME VARCHAR NOT NULL, EMAIL VARCHAR NOT NULL);
INSERT INTO STUDENT VALUES (1, 'John', 'Doe', 'john@gmail.com') TTL 3600;
INSERT INTO STUDENT VALUES (2, 'Alice', 'Smith', 'alice@gmail.com') TTL 3600;
SELECT * FROM STUDENT;
.exit
'@ | & "$PSScriptRoot\\..\\bin\\flexql_client.exe" 127.0.0.1 9000

Stop-Process -Id $server.Id -Force
