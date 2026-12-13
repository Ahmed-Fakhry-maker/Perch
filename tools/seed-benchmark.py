"""Add synthetic tasks to a disposable build/ database, never to user app data."""
import argparse
from pathlib import Path
import sqlite3
import time

parser = argparse.ArgumentParser()
parser.add_argument('--database', type=Path, default=Path('build/data/tasks.db'))
parser.add_argument('--count', type=int, default=10000)
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
database = args.database.resolve()
if root.joinpath('build').resolve() not in database.parents:
    parser.error('Benchmark data must stay inside this project\'s build/ folder.')
if not database.is_file():
    parser.error('Launch the test app once to initialize its database, then close it.')
if not 1 <= args.count <= 100000:
    parser.error('Use between 1 and 100000 synthetic tasks.')
connection = sqlite3.connect(database)
if connection.execute('PRAGMA user_version').fetchone()[0] != 1:
    parser.error('Unexpected database schema.')
names = ['Read a chapter', 'Make time for a walk', 'Sketch the next idea', 'Catch up with a friend',
         'Plan the weekend', 'Finish the design notes', '\u0645\u0631\u0627\u062c\u0639\u0629 \u0627\u0644\u0645\u0647\u0627\u0645 \U0001f331', '100% ready_under\\path']
now = int(time.time())
rows = ((f'[BENCH {i:05d}] {names[i % len(names)]}', int(i % 5 == 0), int(i % 7 == 0), now-i*60, now)
        for i in range(args.count))
with connection:
    connection.executemany('INSERT INTO tasks(title,completed,starred,created_at,updated_at) VALUES(?,?,?,?,?)', rows)
print(f'Synthetic benchmark database: {database}')
print(f'Total tasks: {connection.execute("SELECT count(*) FROM tasks").fetchone()[0]}')
connection.close()
