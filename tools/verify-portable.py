"""Smoke-test the packaged Windows app using disposable data under build/."""
import ctypes
from ctypes import wintypes
from contextlib import closing
import hashlib
import os
from pathlib import Path
import shutil
import sqlite3
import subprocess
import tempfile
import time
import zipfile


ROOT = Path(__file__).resolve().parents[1]


def run_app(folder, working_directory):
    """Start our test instance hidden and close it normally after initialization."""
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    callback_type = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    user32.EnumWindows.argtypes = [callback_type, wintypes.LPARAM]
    user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
    user32.GetClassNameW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
    user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0
    process = subprocess.Popen(
        [str(folder / "Perch.exe")], cwd=working_directory,
        startupinfo=startup,
    )
    try:
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            if process.poll() is not None:
                raise RuntimeError(f"App exited during startup: {process.returncode}")
            windows = []

            @callback_type
            def find_window(handle, _):
                owner = wintypes.DWORD()
                user32.GetWindowThreadProcessId(handle, ctypes.byref(owner))
                if owner.value == process.pid:
                    name = ctypes.create_unicode_buffer(256)
                    user32.GetClassNameW(handle, name, len(name))
                    if name.value == "Perch.MainWindow":
                        windows.append(handle)
                return True

            user32.EnumWindows(find_window, 0)
            database = folder / "data" / "tasks.db"
            if windows and database.is_file():
                # Wait for the transaction and main-window initialization.
                try:
                    with closing(sqlite3.connect(database.as_uri() + "?mode=ro", uri=True)) as db:
                        ready = db.execute("PRAGMA user_version").fetchone()[0] == 3
                except sqlite3.Error:
                    ready = False
                if ready:
                    for handle in windows:
                        user32.PostMessageW(handle, 0x0010, 0, 0)  # WM_CLOSE
                    if process.wait(timeout=10) != 0:
                        raise RuntimeError("App did not shut down successfully")
                    return
            time.sleep(0.05)
        raise RuntimeError("Portable app did not create its database and window")
    finally:
        if process.poll() is None:
            process.kill()
            process.wait()


def main():
    if os.name != "nt":
        raise RuntimeError("This smoke check requires Windows")
    archive = ROOT / "dist" / "Perch-Portable-Windows.zip"
    with zipfile.ZipFile(archive) as release:
        expected = {"Perch.exe", "README.txt", "THIRD_PARTY_NOTICES.txt", "GOOGLE_CALENDAR_SETUP.txt", "perch.portable"}
        if set(release.namelist()) != expected or len(release.infolist()) != len(expected):
            raise RuntimeError("Portable ZIP must contain only the five release files")
        if release.read("perch.portable") != b"":
            raise RuntimeError("Portable marker must be empty")
        built_hash = hashlib.sha256((ROOT / "build" / "Perch.exe").read_bytes()).digest()
        if hashlib.sha256(release.read("Perch.exe")).digest() != built_hash:
            raise RuntimeError("Portable ZIP does not contain the current build")
        with zipfile.ZipFile(ROOT / "dist" / "Perch-Windows.zip") as normal:
            if set(normal.namelist()) != expected - {"perch.portable"}:
                raise RuntimeError("Regular ZIP must contain only executable, README, notices and setup guide")
            guide = (ROOT / "docs" / "GOOGLE_CALENDAR_SETUP.md").read_bytes()
            if normal.read("GOOGLE_CALENDAR_SETUP.txt") != guide or release.read("GOOGLE_CALENDAR_SETUP.txt") != guide:
                raise RuntimeError("Both ZIPs must contain the current Google Calendar setup guide")
        with tempfile.TemporaryDirectory(prefix="portable-check-", dir=ROOT / "build") as temporary:
            base = Path(temporary)
            original = base / "USB folder \u0645\u0647\u0627\u0645"
            original.mkdir()
            release.extractall(original)
            unrelated = base / "unrelated working folder"
            unrelated.mkdir()
            run_app(original, unrelated)
            with closing(sqlite3.connect(original / "data" / "tasks.db")) as db:
                if db.execute("SELECT COUNT(*) FROM tasks").fetchone()[0] != 0:
                    raise RuntimeError("Fresh portable app must have no tasks")
                db.execute(
                    "INSERT INTO tasks(title,starred,created_at,updated_at,due_at,reminder_minutes) "
                    "VALUES(?,1,100,200,2200000000,15)",
                    ("Portable task \u0645\u0647\u0627\u0645 \U0001f331",),
                )
                db.commit()
                saved = db.execute("SELECT * FROM tasks").fetchall()
            moved = base / "different drive folder"
            shutil.copytree(original, moved)
            # Remove the old location so startup cannot accidentally depend on it.
            shutil.rmtree(original)
            run_app(moved, unrelated)
            # Existing USB folders keep working without renaming their marker.
            (moved / 'perch.portable').rename(moved / 'daylight.portable')
            run_app(moved, unrelated)
            with closing(sqlite3.connect(moved / "data" / "tasks.db")) as db:
                if db.execute("SELECT * FROM tasks").fetchall() != saved:
                    raise RuntimeError("Relocating the app changed or lost task data")
                if db.execute("PRAGMA integrity_check").fetchone()[0] != "ok":
                    raise RuntimeError("Portable database failed its integrity check")
            if list(unrelated.iterdir()):
                raise RuntimeError("App wrote to the unrelated working directory")
    print("PASS: clean release files, current binary, portable startup, Unicode path, "
          "unrelated working directory, task/schedule persistence after relocation, "
          "legacy Daylight marker compatibility, database integrity, "
          "and executable-relative data storage.")


if __name__ == "__main__":
    main()
