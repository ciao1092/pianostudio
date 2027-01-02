-- Monthly study competitions between users.
-- Run with the service stopped, before deploying the competition feature.

CREATE TABLE IF NOT EXISTS AppUsers (
    Id INT NOT NULL AUTO_INCREMENT,
    OwnerId VARCHAR(512) NOT NULL,
    DisplayName VARCHAR(256) NOT NULL,
    PictureUrl VARCHAR(1024) NULL,
    LastSeenAt DATETIME(6) NOT NULL,

    PRIMARY KEY (Id),
    UNIQUE INDEX IX_AppUsers_OwnerId (OwnerId)
);

CREATE TABLE IF NOT EXISTS Challenges (
    Id INT NOT NULL AUTO_INCREMENT,
    UserAId VARCHAR(512) NOT NULL,
    UserBId VARCHAR(512) NOT NULL,
    StartMonth VARCHAR(7) NOT NULL,
    CreatedAt DATETIME(6) NOT NULL,

    PRIMARY KEY (Id),
    UNIQUE INDEX IX_Challenges_UserAId_UserBId (UserAId, UserBId),
    INDEX IX_Challenges_UserBId (UserBId)
);

CREATE TABLE IF NOT EXISTS ChallengeMonths (
    Id INT NOT NULL AUTO_INCREMENT,
    ChallengeId INT NOT NULL,
    Month VARCHAR(7) NOT NULL,
    UserAMinutes DOUBLE NOT NULL,
    UserBMinutes DOUBLE NOT NULL,
    UserASessions INT NOT NULL,
    UserBSessions INT NOT NULL,
    UserAActiveDays INT NOT NULL,
    UserBActiveDays INT NOT NULL,
    UserALongestSessionMinutes DOUBLE NOT NULL,
    UserBLongestSessionMinutes DOUBLE NOT NULL,
    UserAAverageSessionMinutes DOUBLE NOT NULL,
    UserBAverageSessionMinutes DOUBLE NOT NULL,
    WinnerOwnerId VARCHAR(512) NULL,
    FinalizedAt DATETIME(6) NOT NULL,

    PRIMARY KEY (Id),
    UNIQUE INDEX IX_ChallengeMonths_ChallengeId_Month (ChallengeId, Month),
    CONSTRAINT FK_ChallengeMonths_Challenges
        FOREIGN KEY (ChallengeId) REFERENCES Challenges (Id) ON DELETE CASCADE
);
