PRAGMA foreign_keys = ON;
BEGIN;

CREATE TABLE Team (
    team_id INTEGER PRIMARY KEY,
    team_name TEXT NOT NULL UNIQUE,
    city TEXT NOT NULL,
    leader_name TEXT NOT NULL
);

CREATE TABLE Opponent (
    opponent_id INTEGER PRIMARY KEY,
    opponent_name TEXT NOT NULL,
    opponent_type TEXT NOT NULL,
    threat_level INTEGER NOT NULL CHECK (threat_level BETWEEN 1 AND 10)
);

CREATE TABLE Fighter (
    fighter_id INTEGER PRIMARY KEY,
    name TEXT NOT NULL UNIQUE,
    rank TEXT NOT NULL CHECK (rank IN ('Developing', 'Ready', 'Advanced', 'Elite')),
    team_id INTEGER NOT NULL REFERENCES Team(team_id),
    training_opponent_id INTEGER REFERENCES Opponent(opponent_id)
);

INSERT INTO Team VALUES
    (1, 'Capsule Team', 'West City', 'Bulma'),
    (2, 'Lookout Team', 'Central City', 'Piccolo'),
    (3, 'Turtle Team', 'East City', 'Master Roshi'),
    (4, 'Reserve Team', 'North City', 'Mr. Popo');

INSERT INTO Opponent VALUES
    (1, 'Frieza', 'Alien', 10),
    (2, 'Cell', 'Bio-Android', 10),
    (3, 'Android 19', 'Android', 6),
    (4, 'Android 20', 'Android', 7),
    (5, 'Raditz', 'Saiyan', 4),
    (6, 'Nappa', 'Saiyan', 5),
    (7, 'Captain Ginyu', 'Alien', 8),
    (8, 'Recoome', 'Alien', 7),
    (9, 'Saibaman', 'Cultivated', 2),
    (10, 'Majin Buu', 'Majin', 10);

INSERT INTO Fighter VALUES
    (1, 'Goku', 'Elite', 3, 1),
    (2, 'Krillin', 'Ready', 3, 9),
    (3, 'Gohan', 'Elite', 2, 2),
    (4, 'Tien', 'Ready', 2, 6),
    (5, 'Yamcha', 'Ready', 3, 9),
    (6, 'Chiaotzu', 'Developing', 2, NULL),
    (7, 'Vegeta', 'Elite', 1, 1),
    (8, 'Piccolo', 'Elite', 2, NULL),
    (9, 'Trunks', 'Advanced', 1, 4),
    (10, 'Android 18', 'Advanced', 1, 3);

COMMIT;