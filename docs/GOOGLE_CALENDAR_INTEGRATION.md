# Google Calendar task publishing

Implemented design, 2026-12-05. The user approved the lean local architecture. Real Google account validation still requires a Desktop OAuth client and browser consent; see [setup](GOOGLE_CALENDAR_SETUP.md).

## Behavior

Publishing is optional and off by default. Connect a Google account, then enable publishing. Perch creates a separate **Perch** calendar in that account. Task values remain authoritative; Google edits are not imported.

```text
event start = dueAt (UTC)
event end = dueAt + 15 minutes
notification = dueAt - reminderMinutes * 60
```

For example, a 15:00 task with a 15-minute lead becomes a 15:00-15:15 event and a 14:45 popup reminder. Events are private and free/transparent. Explicit `useDefault=false` avoids extra calendar-default reminders. Google client/OS settings determine actual alert delivery.

Completed/deleted tasks, cleared schedules and disabled reminders remove their events. Undo/reopen reconciles the latest local state. New exports whose reminder time has passed are skipped visibly. Editing an existing export into the past removes it; merely reaching reminder time does not remove a published event. Native reminder delivery state remains independent.

## Components

```text
MainWindow -> TaskService -> SqliteRepository
                              |
                   atomic task + sync-row change
                              |
                  CalendarSyncService (UI thread)
                              |
                   one lazy network worker
                              |
                       CalendarGateway
                              |
                  GoogleCalendarGateway -> WinHTTP
                       |            |
                 OAuth callback   Credential Manager

worker result -> WM_APP+41 -> UI-thread acknowledgement
```

- `application/calendar_sync.h`: values, repository contract, eligibility and backoff.
- `application/calendar_gateway.h`: provider interface for tests and service orchestration.
- `application/calendar_sync_service.*`: worker, immutable job/result slots, debounce, timers and shutdown.
- `infrastructure/sqlite_repository.*`: migration, transactional triggers and bounded queries.
- `infrastructure/google_calendar_gateway.*`: Google OAuth, identity, provisioning, event reconciliation and error classification. `reconcileCalendarEvent` accepts fake HTTP for deterministic tests.
- `infrastructure/calendar_json.h`: bounded JSON, client-file parsing, payload serialization and UTC mapping.
- `platform/google_http.*`: lazy system WinHTTP session, reused connections, validated TLS, disabled redirects, bounded responses/timeouts and cancellation checkpoints.
- `platform/google_credentials.h`: Windows random/SHA-256, PKCE and current-user Credential Manager.
- `platform/google_oauth_callback.cpp`: temporary loopback listener and testable callback validation.
- `presentation/calendar_window.*`: native settings and explicit publishing opt-in.

Connection settings show the first pending error even when its task has been deleted, so failed remote cleanup remains discoverable and retryable. Task-row status remains visible after a schedule is cleared.

SQLite remains on the UI thread. The worker never receives a database handle. It is created only when needed and sleeps on Windows events when idle. One job/result slot and one operation are in flight. Status is cached with the current 128-row UI page; drawing/accessibility callbacks perform no database I/O.

## Three-table durable state

Transactional migration 2 -> 3 adds tables while preserving existing tasks, IDs and schedules:

| Table | Purpose |
| --- | --- |
| `calendar_metadata` | Stable random database ID, public Desktop client configuration, active Google subject |
| `calendar_connections` | Subject/email, calendar ID, publishing/auth state and initial-scan cursor |
| `calendar_sync` | One row per account/task: desired/acknowledged revisions, event ID/ETag, remote-known flag, retry/error state |

The sync row combines mapping and durable pending work. SQLite triggers run in the task statement's transaction: both changes persist or neither does. Inserts, exported-field edits, deletion and existing Undo paths are covered. Starring and native reminder acknowledgement enqueue nothing. Deletion retains the mapping for cleanup; titles are not duplicated in the queue.

Integer revisions distinguish same-second edits, which coalesce to current task state. Initial publishing scans at most 64 IDs per batch with a persistent cursor; triggers also capture changes during the scan. Queries are independent of UI filters and pagination.

An event ID is committed before its first request. An uncertain insert reuses it. Success records the remote side effect against that event generation even if the task changed during the request; only a matching revision is acknowledged. Confirmed deletion clears the old mapping. Undo after deletion allocates a new ID, and late responses cannot overwrite it.

## Reconciliation and scheduling

- Insert conflicts retrieve the ID and verify private database/task ownership before reconciliation. Unrelated events are never adopted or overwritten.
- Updates patch managed fields using ETags. On 412, retrieve and verify ownership before retrying with the current ETag.
- Deletes treat 404/410 as success. If the initial insert was never confirmed, verify ownership before deleting.
- Unexpected remote deletion clears the lost mapping and pauses that item. **Sync now** explicitly permits republishing with a fresh ID. No webhook or continuous remote polling is needed.

Local edits debounce for about 750 ms, including during an in-flight request. Unrelated UI refreshes do not delay queued work. Ready work proceeds promptly after completion. One timer wakes for the next retry/scan step and stops when there is no work.

Network failures, 429, rate-limit-specific 403 and 5xx use persisted exponential backoff plus jitter, capped at about 43 minutes; Retry-After may extend this up to a day. The latest outstanding transient retry deadline holds the whole connection, preventing an offline/rate-limit retry storm across queued tasks. Permanent item errors do not hold other tasks; Sync now explicitly clears retry deadlines. 401 refreshes once; failed authorization pauses the connection. Permanent errors pause only the affected item. Local tasks/reminders remain usable.

## Authorization and portability

Use the system browser, Authorization Code flow, PKCE S256, random single-use state and an ephemeral `127.0.0.1` callback. Validate method, path, state, duplicate parameters and encoding. Close the listener after consent, cancellation, timeout or shutdown.

Scopes are `calendar.app.created` (manage app-created calendars), `calendar.calendarlist.readonly` (read calendar metadata to recover interrupted setup), and `openid email` (identity). Calendar-list metadata access does not grant access to other calendars' event contents.

Desktop client configuration is public and may be stored in SQLite. Refresh tokens live only in current-user, local-machine Windows Credential Manager, keyed by database, client and Google subject. Access tokens remain in memory until refresh. Refresh checks the authenticated subject before sending queued task content. Databases, logs, portable folders and packages contain no tokens.

Account switching pauses old work and keeps it for reconnection. Disconnect disables dispatch, cancels work, removes local credentials and attempts revocation. Published events remain. Offline revocation failures are explained in the UI. Requests already accepted by Google may finish despite cancellation; persisted event identity supports later reconciliation.

Portable moves retain database identity, task/event mappings and pending work. A new Windows account/computer requires sign-in to the matching Google account. Simultaneous independent copies of a database are not a supported multi-device model.

## Dependencies and verification

The older MinGW SDK lacks WinHTTP/Credential Manager headers. Small adapters declare the documented ABI and load absolute-path Windows system DLLs. Windows supplies networking, TLS, cryptography and credentials. Vendored picojson 1.3.0 includes its BSD license; builds download nothing. JSON is limited to 1 MiB and 32 nesting levels; client files to 64 KiB. Both packages include notices and exclude task data/credentials.

`tests/calendar_tests.cpp` covers payloads, reminder leads, Unicode/escaping, PKCE, callback/client validation, atomic rollback, migrations, coalescing, stale responses, delete/Undo, restart/retry, bounded seeding, account isolation, fake REST responses and real worker completion. Existing core/portable checks remain required. The 50,000,000-byte working-set acceptance criterion remains; see [verification results](VERIFICATION.md) for measured scope. Live OAuth/event/notification delivery requires account testing.

## References

- [Desktop OAuth and PKCE](https://developers.google.com/identity/protocols/oauth2/native-app)
- [Scopes](https://developers.google.com/workspace/calendar/api/auth)
- [Calendar creation](https://developers.google.com/workspace/calendar/api/v3/reference/calendars/insert)
- [Calendar listing](https://developers.google.com/workspace/calendar/api/v3/reference/calendarList/list)
- [Event IDs and reminders](https://developers.google.com/workspace/calendar/api/v3/reference/events/insert)
- [Conditional writes](https://developers.google.com/workspace/calendar/api/guides/version-resources)
- [Error handling](https://developers.google.com/workspace/calendar/api/guides/errors)
