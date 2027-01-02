-- Allow abandoning an active challenge while keeping its historical records.
-- A pair can have more than one challenge over time, so the pair is no longer
-- unique; the application looks up the currently active challenge instead.

ALTER TABLE Challenges
    ADD COLUMN AbandonedAt DATETIME(6) NULL AFTER CreatedAt,
    ADD COLUMN AbandonedByOwnerId VARCHAR(512) NULL AFTER AbandonedAt,
    DROP INDEX IX_Challenges_UserAId_UserBId,
    ADD INDEX IX_Challenges_UserAId_UserBId (UserAId(255), UserBId(255)),
    ADD INDEX IX_Challenges_AbandonedAt (AbandonedAt);
