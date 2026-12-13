# Project-wide app delivery

These instructions apply to every coding chat working in this repository.

## Change the app people run

- The product is Perch, a native Windows C++ application. Implement app features and fixes in `src/` and, when needed, `resources/`.
- `To Do.html` is a historical prototype. Editing it does not change Perch. Only work on that prototype when the user explicitly requests it.
- Use this repository as the source of truth. Changes made in a separate checkout must be integrated into the checkout used to build the delivered app before claiming they are available.

## Deliver changes through the executable

- The user explicitly requests an approval step after each completed change, before adding it to the app they use. Finish implementation and run `./build.ps1 -Test` from the repository root first. Resolve build or test failures and verify the development executable when practical, using disposable data for checks that create or change tasks.
- Once the change is ready, summarize the result and validation, then ask: "Would you like me to add these changes to your Perch app now?" Explain briefly that this confirmation follows the user's project-wide preference recorded here. Until approval, describe the change as ready for approval, not delivered to the app.
- Before approval, leave `dist/`, release ZIPs, and any installed or user-facing executable unchanged. If the user runs the development executable itself, prepare an isolated candidate build instead of replacing that executable.
- Once the user approves the completed change, run `./build.ps1 -Test -Package`. Do not ask again for the same approved delivery unless its scope changes. This command updates `build/Perch.exe`, `dist/Perch/Perch.exe`, `dist/Perch-Portable/Perch.exe`, and both release ZIPs. Verify the packaged result when practical.
- A source-only edit or an updated development executable does not mean the distributed app has been updated.
- A running executable continues using its loaded version. If it prevents replacement, explain that the app must be closed and reopened. Do not forcibly terminate it or discard active timers, schedules, or work.
- If packaging or verification is blocked, state exactly what remains incomplete. Include the absolute path of the executable the user should launch in the final response.

## Preserve work across chats

- Inspect the current working tree before editing. Other project chats may be changing the same files; preserve their changes and avoid overwriting whole files with older copies.
- Do not reset, clean, revert, or discard unrelated work. Do not rebuild repeatedly while another chat is actively editing the same app sources; coordinate delivery when possible.
- Preserve existing task databases, portable `data/` folders, credentials, and settings. Release packages must not contain personal or test data.
