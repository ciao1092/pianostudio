-- Persist the "Escluso dalle statistiche" flag on each slot so it applies
-- consistently to statistics and monthly competitions for every user.

ALTER TABLE Slots
    ADD COLUMN ExcludedFromStats TINYINT(1) NOT NULL DEFAULT 0 AFTER OwnerId;
