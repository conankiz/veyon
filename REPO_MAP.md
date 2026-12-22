# REPO_MAP

Fork of Veyon 4.11.7. Own features are plugins (`*.dll`) loaded by the official Veyon build; don't change `core/`
for them. C++17/Qt 5+6, tabs, no exceptions.

## Directories
- `core/src/`: shared library. `FeatureProviderInterface` (feature plugin base), `Feature` (flags `Mode`/`Action`),
  `FeatureMessage`, `ComputerControlInterface`, `FeatureWorkerManager`, `Screenshot`, `Platform*Functions`
- `master/src/VeyonMaster.cpp`: runs features; starting a `Mode` feature calls `stopFeature()` of all features
- `server/`, `service/`, `worker/`, `cli/`: student side processes and `veyon-cli`
- `plugins/<name>/`: one feature each, found by a glob in `plugins/CMakeLists.txt`, built with `build_veyon_plugin()`
- `tools/windows/`: classroom deployment, `Sync-Veyon.ps1` copies every `*.dll` of the share; guide `HUONG-DAN.md`
- `tests/unit/` (Qt Test), `tests/windows/` (plain Win32, run by CI)

## Patterns to copy
- on/off feature: `plugins/screenlock`; dialog and starting programs as user: `plugins/desktopservices`
- worker replies to the master: `plugins/filetransfer`; Win32 code without Qt: `plugins/demo/DemoWindowList`
- plugin settings: `DECLARE_CONFIG_PROXY` + `IMPLEMENT_CONFIG_PROXY`; teacher's own: `master.userConfigurationObject()`

## Own plugins
- `plugins/networkdiscovery`: finds student computers by UDP broadcast
- `plugins/demo`: sharing one window, sharing a student's screen
- `plugins/exammode`: Edge or Chrome in kiosk mode limited to the exam page
  - `ExamPlan` (URL filters), `ExamSession` (server: time, registry policies, resume), `ExamGuard` (Win32 thread:
    keyboard hook, other windows), `ExamCountdown` (Win32 clock on the thread of the guard), `ExamModeDialog`, `ExamModeFeaturePlugin`
  - state in `HKLM\SOFTWARE\Veyon Exam Mode`; CLI `feature start HOST ExamMode '{"websiteUrl":"...","duration":45}'`
  - another application: `ExamGuard` counts it, `sendAsyncFeatureMessages()` reports it with an image, the master saves it

## Build and test
- `.github/workflows/build-windows-plugin.yml` builds the plugins for the official release and tests them on Windows
- new plugin: add it there (paths, `add_subdirectory`, `ninja`, `cp`)
