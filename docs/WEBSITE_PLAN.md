# Perch website and download plan

**Status:** published on 23 December 2026. The website is at <https://perch-notch.web.app> and the installer is in the [2.0.0 release](https://github.com/Ahmed-Fakhry-maker/Perch/releases/tag/v2.0.0).

**Choices:** 1A, Inno Setup, was approved. 2A, Firebase Hosting, is in use, in the Firebase project `perch-notch`; the pages also work on GitHub Pages.

## Notes

**What each part of the plan became**

| Plan | Result |
| --- | --- |
| Six advantages with real screenshots | Six advantages, and eight screenshots from `docs/images` |
| Download button at the top and bottom | Both point to `PerchSetup.exe` in the latest GitHub release |
| Desktop icon after installation | Created by the installer, with a Start menu icon |
| `PerchSetup.exe` in a separate folder | `.\build.ps1 -Installer` writes it to `build\installer`, never to `dist` |
| English and Arabic | Same structure in both, checked by `tools/verify-website.py` |
| Update and uninstall keep tasks | Checked by `tools/verify-installer.py` with disposable data |

**Decisions made while building**

- Both pages say plainly that Perch's own buttons and menus are in English.
- The contact link opens GitHub Issues until you choose another one.
- The user guide link opens the guide on GitHub, so there is only one copy to maintain.
- Visitors on a phone or Mac see a short message asking them to open the page on a Windows PC.
- The site loads nothing from other companies: no fonts, trackers or cookies.

**Publishing again**

- Put the website online with `firebase deploy --only hosting --project perch-notch`.
- Every GitHub release needs a file named exactly `PerchSetup.exe`, because the download button always opens the newest one.
- Publish the GitHub release before the website, so the download button never opens an older version than the page describes.

**Good to know**

- **The GitHub repository is already public.** Both older Adhan recordings were removed from its history on 14 December 2026. GitHub still serves them to anyone who has the exact address of an old commit, until GitHub Support clears its copies. Versions of Perch before the current recording no longer build from the history.
- The Adhan now included in Perch is Sheikh Ali Ahmed Mulla's, from the Grand Mosque in Makkah. No licence was found for it, and it is included without one by the owner's decision (30 December 2026). The rights holder could ask for it to be removed. The CC0 recording by Aaqib Azeez that it replaced is in the Git history.
- When the version changes, update it at the bottom of both pages. `tools/verify-website.py` fails until they match. The app's own number is in `resources/app.rc`, `resources/app.manifest`, `settings_window.cpp` and `window.cpp`.

## Goal

A public website that shows why Perch is useful and lets anyone download the Windows desktop app. After installation, Perch has an icon on the desktop.

**The visitor's path:** open the website → see the advantages → click **Download for Windows** → run `PerchSetup.exe` → open Perch from the desktop icon.

## Requirements

| # | Requirement | How the plan meets it |
| --- | --- | --- |
| 1 | Show the advantages of Perch | Six advantages with real screenshots |
| 2 | Download the desktop app | A download button at the top and bottom of the page |
| 3 | Desktop icon after installation | The installer creates the shortcut |
| 4 | Easy to use | One page, one main button, no account |
| 5 | Everyone can reach it | Public address, English and Arabic, works on phones and computers |
| 6 | Free tools | Firebase Hosting or GitHub Pages, GitHub Releases and Inno Setup |

Perch runs on 64-bit Windows 10 (version 1607 or later) and Windows 11. Phone and Mac visitors can read the site, but cannot run the app.

## The website

One page, in this order:

| Section | What it shows |
| --- | --- |
| 1. Top | Name, one-sentence description, download button and a screenshot of the notch |
| 2. Advantages | The six advantages below |
| 3. See it work | Screenshots of tasks, quick capture, focus, calendar and prayer times |
| 4. How to install | Three steps, plus help with the Windows warning |
| 5. Questions | Is it free? Where are my tasks saved? How do I uninstall it? |
| 6. Bottom | Download button again, version, user guide and contact link |

### Draft text for the top

> **A quiet place for what's next.**
>
> Perch keeps your tasks, reminders and focus timer in a small notch at the top of your Windows screen.
>
> **[ Download for Windows ]**
>
> Free. Windows 10 and 11, 64-bit. No account needed.

### Draft text for the advantages

| Advantage | Text |
| --- | --- |
| Always within reach | Open your tasks from the top of the screen without leaving your work. |
| Type naturally | Write "Meeting tomorrow at 3pm" in English or Arabic, and Perch suggests the date and time. |
| Reminders that don't interrupt | Small cards let you finish, snooze or dismiss a task. They never take over your keyboard. |
| Focus when you need it | Start a focus session with breaks, or use the stopwatch. |
| Calendar and prayer times | See Gregorian and Hijri dates together, and choose an Adhan reminder for your city. |
| Your tasks stay with you | Tasks are saved on your computer. Perch works offline and needs no account. |

Only features that already work will appear on the site. Taskbar styling will be added when it is ready.

### Look

- Perch's own colors: charcoal `#101719` and seafoam `#80E5C5`, with the bird logo.
- Dark by default to match the app, with large readable text.
- Arabic version laid out from right to left.
- Plain HTML and CSS with very little JavaScript, so it loads quickly and is simple to maintain.

## The installer

- One file: `PerchSetup.exe`.
- Adds Perch to the **desktop** and the **Start menu**.
- Installs for the current user, so no administrator password is needed.
- Can be removed from Windows Settings. Uninstalling keeps the person's tasks unless they delete them.
- Installing a newer version keeps existing tasks and settings.

**Known limit:** Perch is not signed, so Windows may show "Windows protected your PC". The website will explain this honestly. Avoiding it usually requires a paid signing service.

## Tools to choose

| Part | Recommended | Alternative |
| --- | --- | --- |
| Installer | **1A. Inno Setup:** free and widely used. Needs a 10.6 MB download to this PC | **1B. Custom installer:** no download, but slower to build and less proven |
| Website hosting | **2A. Firebase Hosting:** free `.web.app` address. Needs a Google sign-in | **2B. GitHub Pages:** free `github.io` address |
| Download file | **GitHub Releases:** free. Firebase's free plan blocks `.exe` files | – |

## All tools Claude will use

This list assumes the recommended choices, 1A and 2A.

| Tool | Used for | On this PC? |
| --- | --- | --- |
| Claude Code | Writing the installer script and website, and running the tests | Yes |
| Visual Studio C++ tools and `build.ps1` | Building and testing `Perch.exe` | Yes |
| Inno Setup 6.7.3 | Creating `PerchSetup.exe` | Yes. Installed on 14 December 2026 |
| winget | Installing Inno Setup from its official release | Yes |
| HTML, CSS and a little JavaScript | The website. No framework | Nothing to install |
| Claude's built-in browser | Checking the website at phone and computer sizes | Yes |
| Git | Saving versions of the work | Yes |
| GitHub CLI (`gh`) | Publishing the installer to GitHub Releases | Yes. May need your sign-in |
| Firebase CLI (`firebase`) | Putting the website online | Yes. May need your sign-in |

All of these are free for this plan, apart from your existing Claude plan.

## Files to add or change

All paths are inside `D:\projects\Perch`.

| File | Purpose |
| --- | --- |
| `installer/Perch.iss` | Installer settings: shortcuts, updates and uninstall |
| `build.ps1` | Also creates `PerchSetup.exe`, in a separate test folder until you approve publishing |
| `website/index.html` | English page |
| `website/ar/index.html` | Arabic page |
| `website/styles.css` | Colors and layout for both pages |
| `website/images/` | Logo and screenshots |
| `firebase.json` | Hosting settings |
| `README.md` | Download and installation instructions |

## Steps and time

| Step | Result | Days |
| --- | --- | --- |
| 1 | Installer built and tested: install, desktop icon, update and uninstall | 1–2 |
| 2 | Website built and shown to you on this PC | 1–2 |
| 3 | Your changes, then publishing the download and website | 1 |
| | **Total** | **3–5** |

These are estimates.

**Later, with its own approval:** changing the taskbar style and position. Windows 10 first (5–8 days), then Windows 11 (5–10 days, where some options may not be possible).

## Done when

- [x] The page opens correctly on a phone and a computer, in English and Arabic.
- [x] The download button downloads the current `PerchSetup.exe`.
- [x] Installing adds a working Perch icon to the desktop.
- [x] Updating keeps existing tasks.
- [x] Uninstalling removes the app and its shortcuts, and keeps the person's tasks.

## Needed from you

**Before step 1:** approval of this plan and a choice of tools. Done.

**Before publishing:**

- [x] A GitHub repository for Perch. It must be public for public downloads.
- [x] The Adhan recording replaced with Sheikh Ali Ahmed Mulla's, without a licence (owner's decision).
- [x] The old recordings removed from the public Git history.
- [ ] GitHub Support asked to clear its stored copies of the old commits.
- [x] Your Google sign-in, for Firebase.
- [ ] The contact link to show on the website.

## Approval points

1. **Start building:** covers steps 1 and 2 on this PC only.
2. **Publish:** asked separately, after you have seen the website and tried the installer.

Your own copy of Perch and your real tasks will not be changed without asking.
