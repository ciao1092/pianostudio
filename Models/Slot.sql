-- 
-- 

CREATE TABLE Slots (
    Id INT NOT NULL AUTO_INCREMENT,
    StartDateTime DATETIME NOT NULL,
    EndDateTime DATETIME NOT NULL,
    Materia VARCHAR(100) NOT NULL,
    Argomento VARCHAR(255) NOT NULL,
    OwnerId VARCHAR(512) NOT NULL,

    PRIMARY KEY (Id),
    INDEX IX_Slots_OwnerId (OwnerId)
);