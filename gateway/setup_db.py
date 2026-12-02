import sqlite3

def create_database():
    conn = sqlite3.connect('tinyml_data.db')
    cursor = conn.cursor()

    cursor.execute('''
        CREATE TABLE IF NOT EXISTS inferences (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            timestamp DATETIME DEFAULT CURRENT_TIMESTAMP,
            device_mac TEXT,
            ml_class TEXT,
            confidence REAL,
            dominant_freq_hz INTEGER,
            rms_vibration_mg INTEGER,
            sequence_id INTEGER
        )
    ''')

    conn.commit()
    conn.close()
    print("Database 'tinyml_data.db' and table 'inferences' ready!")

if __name__ == "__main__":
    create_database()
