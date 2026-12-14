# Perch: Google Calendar setup

For Perch 2.0 on Windows 10 version 1607 or later, or Windows 11.
Google setup steps checked against official documentation on 6 December 2026.
Console labels may change; use the official links below if a menu moves.

This guide connects reminders to the Google Calendar associated with your
Google/Gmail account. Events appear in a separate **Perch** calendar.
Local tasks work without an account; Calendar publishing is optional.

## Before you begin

You need Perch, a Google account with Calendar enabled, internet access,
and a browser on the same Windows computer. A work/school account may require
its administrator to allow the app.

Choose your starting point:

- **You received a Desktop OAuth client JSON from your app maintainer:** start
  at step 5. In Testing mode, the maintainer must first add your email as a test
  user. Each user connects their own account.
- **You are setting this up yourself:** complete steps 1-7 with your own Cloud
  project and email addresses.
- **You maintain a release for other people:** also read the distribution section.

## 1. Create or select a Cloud project

Open [Google Cloud Console](https://console.cloud.google.com/). Use the project
selector to create/select a project, for example **Perch Calendar**.
Keep this same project selected throughout setup.

## 2. Enable Google Calendar API

Open **APIs & Services > Library**, find **Google Calendar API**, and choose
**Enable**. Review any terms Google presents and accept only if you agree.
Verify that the API shows as enabled in your selected project.

Official instructions: [Enable Calendar API and create a Desktop client](https://developers.google.com/workspace/calendar/api/quickstart/python#enable_the_api).
Only the Cloud configuration applies here; the packaged Perch app needs no
Python installation or Google SDK.

## 3. Configure consent and allowed users

Open **Google Auth platform > Branding** (older consoles: **OAuth consent
screen**), and select **Get started** if needed. Enter an app name, your support
email, and contact email. Choose **External** for personal Gmail or users outside
your organization; **Internal** is for an eligible Workspace organization.
Review Google's User Data Policy before agreeing and creating the configuration.

For an External app in **Testing**, open **Audience > Test users > Add users**.
Add the exact Google email each tester will use, including your own, and save.
Being the project owner does not replace this step.

Open **Data Access > Add or remove scopes**, declare the four scopes below,
and save. Search for them or enter their full values if necessary.

Official instructions: [Configure OAuth consent](https://developers.google.com/workspace/guides/configure-oauth-consent).

| Scope Perch requests | Purpose in Perch |
| --- | --- |
| `openid` | Identify the connected Google account. |
| `email` (console may show `https://www.googleapis.com/auth/userinfo.email`) | Display its email and verify the account before syncing. |
| `https://www.googleapis.com/auth/calendar.app.created` | Create the Perch calendar and manage its events. |
| `https://www.googleapis.com/auth/calendar.calendarlist.readonly` | Find calendar metadata when recovering interrupted setup. |

Perch does not request Gmail mailbox access or other calendars' event
contents. See [Google's Calendar scope reference](https://developers.google.com/workspace/calendar/api/auth).

## 4. Create and download the Desktop OAuth client

In **Google Auth platform > Clients**, select **Create client**, choose
**Desktop app**, enter a name such as **Perch Windows Desktop**, and create it.
Download its JSON file. The name may start with `client_secret_` and end with
`.apps.googleusercontent.com.json`; renaming is optional.

Use a **Desktop app** JSON, not an API key, Web application client, or
service-account key. Keep the downloaded JSON intact. Desktop loopback redirects
are supported: Perch chooses a temporary local port and handles the callback.
No website, hosted callback server, or copied authorization code is required.

Official instructions: [Desktop OAuth](https://developers.google.com/identity/protocols/oauth2/native-app).

## 5. Connect your account in Perch

1. Open the notch, click the four dots and choose **Google**.
2. Choose **Load client file** and select the Desktop JSON.
3. Choose **Connect Google**. Your default browser opens Google sign-in.
4. Select your intended account and review/allow the requested permissions.
   It must be an allowed test user while the OAuth app is in Testing.
5. Finish within three minutes, with Perch open. If sign-in times out, close
   the old sign-in tab and start a fresh **Connect Google** attempt.
6. Return to Perch and verify the connected email.
7. Select **Automatically publish tasks with future reminders**. Existing
   eligible tasks can also be published, so review their schedules first.

Perch creates or recovers its dedicated calendar during connection. Retain
the same OAuth client for an existing database: a different OAuth app cannot
manage the original app's calendars.

If Google shows an unverified-app notice, confirm with the maintainer that
this is the intended test app and account. A production release needs the
app owner's verification work described below.

## 6. Create a test task and confirm synchronization

1. Add a task named **Calendar setup test**.
2. Check its date and choose a time at least 15 minutes in the future.
3. Choose **5 minutes before** and save with **Add task**.
4. Keep Perch open and online until the opened task shows **Google Calendar: Synced**.
   **Sync now** is available in the Google Calendar panel when publishing is on.
5. Open [Google Calendar](https://calendar.google.com/) with the same account.
   Under **My calendars**, enable **Perch** and open the task's date.
6. Open the event and confirm the title, start time, calendar, and
   **5 minutes before** notification. Its duration is 15 minutes, visibility
   private, and availability free.

Windows and Google Calendar may display different time zones. Compare their
settings before deciding that an event is early or late. For example, 23:55
Cairo in December is the same instant as 22:55 CET.

Edit the task title or time to check updates, and wait for **Synced** again.
Completing it removes the event; reopening with a future reminder republishes
it. Delete the sample task in Perch when finished to remove its event too.
Undo reconciles the latest task state. Calendar edits do not update Perch
and may be overwritten by later task changes. Avoid adding guests to these events.

## 7. Enable and test notifications

On the target device, sign in to the same account and make sure the Perch
calendar is visible/synchronized. Allow Google Calendar notifications in the
browser or mobile app and in system settings. Check Do Not Disturb/Focus settings
if alerts are silent. Wait for a test reminder to confirm delivery on that device.

**Synced confirms event publication, not notification delivery.** Published
reminders can alert after you exit Perch, depending on the Calendar client/device.
Keep Perch open and online to send new tasks and changes. Its local reminders
stay enabled too, so both apps can alert.

Tasks without a date/time or with **No reminder** stay local. New exports whose
reminder time already passed are skipped; reschedule sufficiently far into the
future. A 15:00 task with a 15-minute reminder must be published before 14:45.
Clearing a published task's schedule or disabling its reminder removes its event.

## Troubleshooting

| What you see | What to check or do |
| --- | --- |
| Connect Google disabled | Load a Desktop JSON; wait for any current operation to finish. |
| Invalid client file / invalid_client | Download the correct Desktop client's JSON again. Confirm the client still exists. |
| access_denied / tester not allowed | Add the sign-in email under Audience > Test users, save, and reconnect. Check Workspace policy with your administrator. |
| API disabled / accessNotConfigured | Enable Calendar API in the project owning the loaded client. Retry after the change takes effect. |
| redirect_uri_mismatch | Check that the JSON is for a Desktop app and start a fresh Connect Google attempt. |
| Sign-in timed out / callback unreachable | Keep Perch open on the browser's computer. Retry with fresh sign-in; check whether local security policy blocks loopback connections. |
| Reconnect required / invalid_grant | Choose Connect Google again. Access may have expired or been revoked. |
| Pending | Keep Perch open and online. Retries are automatic; fix the displayed connection error and choose Sync now. |
| Reminder already passed | Move the task/reminder into the future. |
| Event missing after Synced | Check account, date, time zone, and Perch calendar visibility. If deleted in Google, choose Sync now to republish it. |
| Event exists without an alert | Check its reminder and Calendar/system notification settings; test another future reminder. |

External apps in Testing receive refresh tokens that expire after seven days
for these Calendar permissions. Reconnect when needed; this is a Google testing
restriction. Production grants can also expire or be revoked. See
[Google's refresh-token rules](https://developers.google.com/identity/protocols/oauth2#expiration).

## Pausing, disconnecting, and moving computers

Uncheck automatic publishing to pause sync. **Disconnect** removes this Windows
account's token and attempts revocation. Both leave published events in Calendar.
After disconnecting, remove the dedicated calendar in Google's settings if you
want to remove its events. If offline revocation failed, review
[your Google account connections](https://myaccount.google.com/connections).

Refresh tokens stay in Windows Credential Manager; access tokens stay in memory.
The database contains imported client configuration and sync mappings. Protect
backups and do not share your task database as a setup template.

For portable use, exit Perch from the tray before moving its folder and keep one active
database copy. On a different computer or Windows account, connect the same
Google account again. Pending tasks travel with the database; tokens do not.

## Distributing Perch to other users

An OAuth client identifies the app; each user's consent authorizes their own
account. A Testing project serves the test users listed in its Audience page.
For independent personal setup, another user can follow steps 1-7 in their own
project, starting with their own task database.

For a shared public release, the maintainer manages the Cloud project and
Desktop client. Configure accurate branding, support/contact details and required
website/privacy-policy links, declare all scopes, and complete the verification
requirements Google shows. Use **Audience** to publish to Production when ready.
Publishing alone does not complete verification or override Workspace policy.
See [Google's production verification guide](https://developers.google.com/identity/protocols/oauth2/production-readiness/sensitive-scope-verification).

This Perch build still requires each user to load the intended Desktop JSON
once, sign in themselves, and enable publishing. Supply only the intended
Desktop client configuration through your release process; never distribute a
signed-in database, access/refresh tokens, service-account keys, or Web app
secrets. Desktop clients are public clients; Perch uses PKCE for sign-in.

## Setup checklist

- [ ] Calendar API enabled in the client's project.
- [ ] Consent configured, scopes declared, and sign-in email allowed.
- [ ] Desktop JSON downloaded and loaded in Perch.
- [ ] Correct account connected and publishing enabled.
- [ ] Future test task shows Synced and appears in the Perch calendar.
- [ ] Title, time zone, and reminder checked in Google Calendar.
- [ ] Actual notification tested on the desired device.

Live validation on 5 December 2026 confirmed Google sign-in, sample task
publication, and its five-minute reminder in Google Calendar. Actual timed
notification delivery was not observed; test it on your device.
