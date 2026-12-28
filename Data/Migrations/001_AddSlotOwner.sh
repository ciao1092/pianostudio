#!/usr/bin/env bash
set -euo pipefail

# Run with the service stopped, before starting the owner-aware backend.
# Usage: ./Data/Migrations/001_AddSlotOwner.sh [database]
# The database defaults to "pianostudio" and can also be set with DB_NAME.
# Existing slots are assigned to the configured local admin (Auth:Username),
# except rows whose Materia starts with "Silvia:", which go to Silvia's
# current OIDC owner key and have that prefix removed from Materia.
# If Auth:Username is not "admin", update LOCAL_OWNER_ID before running.

DB_NAME="${1:-${DB_NAME:-pianostudio}}"
LOCAL_OWNER_ID="local:admin"
SILVIA_OWNER_ID="oidc:silvia"

if command -v mariadb >/dev/null 2>&1; then
    MARIADB=mariadb
elif command -v mysql >/dev/null 2>&1; then
    MARIADB=mysql
else
    echo "Error: neither 'mariadb' nor 'mysql' client was found." >&2
    exit 1
fi

read -r -p "MariaDB username: " DB_USER
read -r -s -p "MariaDB password: " DB_PASS
printf '\n'

if [[ -z "$DB_USER" ]]; then
    echo "Error: username cannot be empty." >&2
    exit 1
fi

MYSQL_PWD="$DB_PASS" "$MARIADB" \
    --user="$DB_USER" \
    --database="$DB_NAME" \
    --batch \
    <<SQL
ALTER TABLE Slots
    ADD COLUMN OwnerId VARCHAR(512) NULL AFTER Argomento;

UPDATE Slots
SET OwnerId = CASE
    WHEN Materia LIKE 'Silvia:%' THEN '${SILVIA_OWNER_ID}'
    ELSE '${LOCAL_OWNER_ID}'
END
WHERE OwnerId IS NULL;

UPDATE Slots
SET Materia = LTRIM(SUBSTRING(Materia, CHAR_LENGTH('Silvia:') + 1))
WHERE OwnerId = '${SILVIA_OWNER_ID}'
    AND Materia LIKE 'Silvia:%';

ALTER TABLE Slots
    MODIFY COLUMN OwnerId VARCHAR(512) NOT NULL;

CREATE INDEX IX_Slots_OwnerId ON Slots (OwnerId);
SQL
