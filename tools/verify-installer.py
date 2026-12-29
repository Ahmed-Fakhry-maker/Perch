"""Install, open, update and uninstall Perch for this Windows user, with disposable data.

Build first with build.ps1 -Installer. The test stops at once if Perch is already installed, never
opens the normal data folder, and uses its own registry key in place of the real startup entry.
"""
from contextlib import closing
import ctypes
from ctypes import wintypes
import hashlib
import os
from pathlib import Path
import sqlite3
import subprocess
import tempfile
import time
import winreg

ROOT = Path(__file__).resolve().parents[1]
APP = Path(os.environ["LOCALAPPDATA"]) / "Programs" / "Perch"
REAL_DATA = Path(os.environ["LOCALAPPDATA"]) / "Perch"
UNINSTALL = r"Software\Microsoft\Windows\CurrentVersion\Uninstall\{6F0B5C6E-0B1B-4C0E-9C59-5D0B7E6C2A41}_is1"
REAL_RUN = r"Software\Microsoft\Windows\CurrentVersion\Run"
TEST_RUN = r"Software\PerchInstallerTest"
FILES = {"Perch.exe", "README.txt", "THIRD_PARTY_NOTICES.txt", "unins000.exe", "unins000.dat"}

user32 = ctypes.WinDLL("user32")
CALLBACK = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
user32.EnumWindows.argtypes = [CALLBACK, wintypes.LPARAM]
user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
user32.GetClassNameW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
user32.FindWindowW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR]
user32.FindWindowW.restype = wintypes.HWND
user32.IsWindowVisible.argtypes = [wintypes.HWND]
user32.ShowWindow.argtypes = [wintypes.HWND, ctypes.c_int]
kernel32 = ctypes.WinDLL("kernel32")
kernel32.WritePrivateProfileStringW.argtypes = [wintypes.LPCWSTR] * 4


def powershell(script):
    script = "[Console]::OutputEncoding=[Text.Encoding]::UTF8;" + script
    return subprocess.run(["powershell", "-NoProfile", "-Command", script], check=True, capture_output=True, encoding="utf-8").stdout.strip()


def registry(path, name):
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, path) as key:
            return winreg.QueryValueEx(key, name)[0]
    except FileNotFoundError:
        return None


def installed_processes():
    """Only the copy this test installed, never another running Perch."""
    found = powershell(f"Get-Process Perch -ErrorAction SilentlyContinue | Where-Object Path -eq '{APP / 'Perch.exe'}' | ForEach-Object Id; exit 0")
    return {int(line) for line in found.split()}


def command_lines(processes):
    found = powershell("Get-CimInstance Win32_Process -Filter \"Name='Perch.exe'\" | ForEach-Object { \"$($_.ProcessId) $($_.CommandLine)\" }")
    return {int(pid): line for pid, _, line in (row.partition(" ") for row in found.splitlines()) if int(pid) in processes}


def taskbar_showing():
    return bool(user32.IsWindowVisible(user32.FindWindowW("Shell_TrayWnd", None)))


def stays_hidden():
    """Explorer shows the taskbar again shortly after auto-hide is turned on; the dock must undo that."""
    time.sleep(2)
    return not any(taskbar_showing() or time.sleep(0.1) for _ in range(20))


def hidden_again():
    """Shows the taskbar the way Windows sometimes does on its own; the dock must hide it again."""
    user32.ShowWindow(user32.FindWindowW("Shell_TrayWnd", None), 8)  # SW_SHOWNA
    try:
        return wait(lambda: not taskbar_showing(), "the dock to hide the taskbar again")
    except AssertionError:
        return False


def main_windows(processes):
    windows = []

    @CALLBACK
    def visit(handle, _):
        owner, name = wintypes.DWORD(), ctypes.create_unicode_buffer(64)
        user32.GetWindowThreadProcessId(handle, ctypes.byref(owner))
        user32.GetClassNameW(handle, name, len(name))
        if owner.value in processes and name.value == "Perch.MainWindow":
            windows.append(handle)
        return True

    user32.EnumWindows(visit, 0)
    return windows


def wait(condition, what):
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        value = condition()
        if value:
            return value
        time.sleep(0.2)
    raise AssertionError(f"Timed out: {what}")


def exit_perch():
    processes = installed_processes()
    if not processes:
        return
    for window in wait(lambda: main_windows(processes), "Perch window"):
        user32.PostMessageW(window, 0x0111, 6501, 0)  # the tray's Exit command
    wait(lambda: not installed_processes(), "Perch to exit")


def run(program, log):
    return subprocess.run([str(program), "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART", f"/LOG={log}"], timeout=180).returncode


def snapshot():
    """The real tasks and settings, so any change to them is noticed."""
    files = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in REAL_DATA.glob("*") if p.is_file()} if REAL_DATA.is_dir() else {}
    return files, registry(REAL_RUN, "Perch")


def titles(database):
    with closing(sqlite3.connect(database)) as db:
        return [row[0] for row in db.execute("SELECT title FROM tasks")]


def main():
    desktop, programs = powershell("[Environment]::GetFolderPath('Desktop');[Environment]::GetFolderPath('Programs')").splitlines()
    shortcuts = [Path(desktop) / "Perch.lnk", Path(programs) / "Perch.lnk"]
    if APP.exists() or registry(UNINSTALL, "DisplayName") or any(link.exists() for link in shortcuts):
        raise SystemExit("Perch is already installed for this user. Nothing was tested or changed.")
    before = snapshot()

    output = ROOT / "build" / "installer-test"
    compiler = next(p for p in (Path(os.environ[v]) / s / "Inno Setup 6" / "ISCC.exe" for v, s in
                    (("LOCALAPPDATA", "Programs"), ("ProgramFiles(x86)", ""), ("ProgramFiles", ""))) if p.is_file())
    subprocess.run([str(compiler), "/Qp", f"/DRunKey={TEST_RUN}", f"/O{output}", str(ROOT / "installer" / "Perch.iss")], check=True, stdout=subprocess.DEVNULL)
    setup, uninstall = output / "PerchSetup.exe", APP / "unins000.exe"

    with tempfile.TemporaryDirectory(prefix="data-", dir=output, ignore_cleanup_errors=True) as temporary:
        data = Path(temporary) / "tasks"
        try:
            assert run(setup, output / "install.log") == 0, "Install failed"
            assert {p.name for p in APP.iterdir()} == FILES, f"Unexpected files: {list(APP.iterdir())}"
            assert registry(UNINSTALL, "DisplayName") == "Perch"
            for link in shortcuts:
                target = powershell(f"(New-Object -ComObject WScript.Shell).CreateShortcut('{link}').TargetPath")
                assert link.is_file() and Path(target) == APP / "Perch.exe", f"Bad shortcut: {link} -> {target}"
            print("PASS: installs without an administrator, with desktop and Start menu icons.")

            # Open what the desktop icon points to, with disposable data.
            subprocess.Popen([target, "--background", "--data-dir", str(data)])
            wait(lambda: main_windows(installed_processes()), "Perch to open")
            wait((data / "tasks.db").is_file, "task database")
            exit_perch()
            with closing(sqlite3.connect(data / "tasks.db")) as db, db:
                db.execute("INSERT INTO tasks(title,created_at,updated_at) VALUES('Kept task',1,1)")
            print("PASS: the desktop icon's program opens and saves tasks.")

            # Update while Perch is open and its dock hides the taskbar, over files that differ. Hiding the
            # taskbar starts a helper copy of Perch with no window, which Windows' Restart Manager cannot close.
            for key in ("Dock", "DockTaskbar"):
                assert kernel32.WritePrivateProfileStringW("Extras", key, "1", str(data / "settings.ini"))
            subprocess.Popen([target, "--background", "--data-dir", str(data)])
            old = wait(lambda: main_windows(installed_processes()) and installed_processes(), "Perch to reopen")
            taskbar = bool(user32.FindWindowW("Shell_TrayWnd", None))
            if taskbar:
                old = wait(lambda: len(installed_processes()) == 2 and installed_processes(), "the taskbar helper to start")
                assert stays_hidden(), "The dock left the taskbar showing"
                time.sleep(6)  # past the first few seconds, when Perch checks most often
                assert hidden_again(), "The dock left the taskbar showing after Windows showed it"
            (APP / "README.txt").write_text("old version")
            assert run(setup, output / "update.log") == 0, "Update failed"
            assert "old version" not in (APP / "README.txt").read_text(encoding="utf-8"), "Files were not updated"
            new = wait(lambda: main_windows(installed_processes()) and installed_processes(), "Perch to open again after the update")
            assert not old & new, "The old copy is still running"
            reopened = list(command_lines(new).values())
            assert any("--background" in line and str(data) in line for line in reopened), f"Reopened differently: {reopened}"
            assert titles(data / "tasks.db") == ["Kept task"], "The update changed the tasks"
            assert not taskbar or stays_hidden(), "The taskbar showed after the update"
            print("PASS: an update closes Perch" + (" while its dock keeps the taskbar hidden" if taskbar else " (no taskbar here to hide)") +
                  ", replaces it, opens it again with the same data and keeps tasks.")

            assert run(uninstall, output / "refused.log") != 0 and (APP / "Perch.exe").is_file(), "Uninstalled while open"
            exit_perch()
            assert not taskbar or wait(taskbar_showing, "the taskbar to come back"), "Exiting left the taskbar hidden"
            with winreg.CreateKey(winreg.HKEY_CURRENT_USER, TEST_RUN) as key:
                winreg.SetValueEx(key, "Perch", 0, winreg.REG_SZ, f'"{APP / "Perch.exe"}" --background')
            assert run(uninstall, output / "uninstall.log") == 0, "Uninstall failed"
            wait(lambda: not APP.exists(), "the program folder to be removed")
            assert not any(link.exists() for link in shortcuts), "A shortcut was left behind"
            assert registry(UNINSTALL, "DisplayName") is None and registry(TEST_RUN, "Perch") is None, "A registry entry was left behind"
            assert titles(data / "tasks.db") == ["Kept task"], "Uninstalling changed the tasks"
            print("PASS: uninstalling waits for Perch to close, removes the app, icons and startup entry, and keeps tasks.")
        finally:
            exit_perch()
            if uninstall.is_file():
                run(uninstall, output / "cleanup.log")
            try:
                winreg.DeleteKey(winreg.HKEY_CURRENT_USER, TEST_RUN)
            except FileNotFoundError:
                pass
    assert snapshot() == before, "The real tasks or startup setting changed"
    print("PASS: the real tasks and startup setting did not change.")


if __name__ == "__main__":
    main()
