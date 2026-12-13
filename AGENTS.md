# Working on Perch

- Perch is a native Windows C++14 app. Change it in `src/` and `resources/`. It shares no files or data with Tandone (`To-Do-List`).
- Inspect the working tree first and preserve other people's changes. Do not reset, clean or discard unrelated work.
- Run `./build.ps1 -Test` after a change. New files matching `tests/*_tests.cpp` are picked up automatically.
- Test with `--data-dir <disposable folder>`. Never use or change the owner's task database, credentials or startup setting.
- `./build.ps1 -Test -Package` updates the app in `dist/`. A running copy blocks replacement: ask for it to be closed from the tray, and never stop it by force.
- Add a versioned migration for any schema change. Keep the copy made before an upgrade.
- Release files are listed explicitly in `build.ps1`. Never package a data folder.
