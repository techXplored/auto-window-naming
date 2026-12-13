# Changelog

## 1.1.2

- Sort by title, application, naming mode, or status by clicking its column header.
- Toggle ascending/descending order and show the active direction in the header.
- Keep sorting across live refreshes while retaining the selected window and unapplied custom text.
- Add native header-click integration checks using per-monitor DPI coordinates.

## 1.1.1

- Rename the application and download executable to Taskbar Title Manager / TaskbarTitleManager.exe.
- Clarify taskbar and Alt+Tab caption wording, including the limit for application-drawn headers.
- Migrate same-folder startup entries from the previous executable while preserving saved window choices.
- Keep the automatic ChatGPT naming mode and existing repository links.

## 1.1.0

- Add a native Manage windows panel with application/window search and live status.
- Choose unchanged, automatic ChatGPT, or custom naming per eligible window.
- Maintain custom titles on selected ChatGPT and other application windows.
- Remember choices across updater restarts without applying old rules to replacement windows.
- Keep explicit window choices when changing the default ChatGPT automatic policy.
- Open the panel on a normal launch; use quiet background startup at sign-in.
- Preserve unsaved text during list refresh and support native keyboard navigation and DPI-aware layout.
- Publish expanded integration tests, source, and validation evidence.

## 1.0.0

Initial standalone C release: automatic ChatGPT captions, tray controls, and optional sign-in startup.
