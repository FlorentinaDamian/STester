CREATE TABLE servere (
    id SERIAL PRIMARY KEY,
    tip TEXT NOT NULL CHECK (tip IN ('HTTP','FTP','SMTP')),
    host TEXT NOT NULL,
    port INT NOT NULL,
    UNIQUE(host, port)
);

CREATE TABLE suite_teste (
    id SERIAL PRIMARY KEY,
    server_id INT REFERENCES servere(id) ON DELETE CASCADE,
    data_creare TIMESTAMP DEFAULT NOW()
);
CREATE TABLE teste (
    id SERIAL PRIMARY KEY,
    suite_id INT REFERENCES suite_teste(id) ON DELETE CASCADE,
     tip TEXT NOT NULL CHECK (tip IN ('LATENTA','GET','POST','HEAD','OPTIONS','USER','PASS','CWD','PORT','TYPE','MODE','RETR','ABOR','STOR','LIST','PWD','QUIT','HELO','MAIL FROM','RCPT TO','DATA')),
    parametri JSONB
);

CREATE TABLE rulari (
    id SERIAL PRIMARY KEY,
    server_id INT REFERENCES servere(id) ON DELETE CASCADE,
    suite_id INT REFERENCES suite_teste(id) ON DELETE CASCADE,
    start_time TIMESTAMP DEFAULT now(),
    end_time TIMESTAMP
);

CREATE TABLE rezultate (
    id SERIAL PRIMARY KEY,
    rulare_id INT REFERENCES rulari(id) ON DELETE CASCADE,
    test_id INT REFERENCES teste(id) ON DELETE CASCADE,
    succes BOOLEAN NOT NULL,
    latenta_ms INT,
    mesaj TEXT
);

CREATE TABLE loguri (
    id SERIAL PRIMARY KEY,
    rulare_id INT REFERENCES rulari(id) ON DELETE CASCADE,
    timestamp TIMESTAMP DEFAULT now(),
    nivel TEXT CHECK (nivel IN ('INFO','WARN','ERROR')),
    mesaj TEXT NOT NULL
);
