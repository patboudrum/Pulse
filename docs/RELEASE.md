# Making a release

Everything here is by hand on purpose: a release is a decision, and nothing publishes by itself.
`test_releasemetadata` fails while the files below disagree about the version, so a forgotten one is caught by `ctest` (and by the CI).

## 1. Before

- [ ] `main` is green on the **CI** and the **Windows package** workflows.
- [ ] `docs/QA.md` has been gone through on Windows 11 and Fedora KDE (Wayland and X11); the *Journal* table at its end has a line for each, with the version.
- [ ] No known bug that loses data or the user's files.

## 2. Set the version (`X.Y.Z`)

The number is written in six places; change them in one commit, `ctest -R test_releasemetadata` checks they agree:

| File | What |
|---|---|
| `CMakeLists.txt` | `project(PULSE VERSION X.Y.Z` (the program, the About box, `--version`, the Windows file properties read it) |
| `vcpkg.json` | `"version-string"` |
| `packaging/windows/pulse.iss` | `#define MyAppVersion` (the CI passes `/DMyAppVersion=` too) |
| `packaging/rpm/pulse-player.spec` | `Version:` and a new top entry of `%changelog` |
| `resources/linux/org.pulseplayer.Pulse.metainfo.xml` | a new first `<release version= date= type="stable">` with its notes |
| `CHANGELOG.md` | rename the top section to `## [X.Y.Z] — YYYY-MM-DD`, start a new `## [Unreleased]` above it when work goes on |

Semantic versioning: a skin format change that breaks existing skins, or a settings change that cannot be read by the previous version, is a major / minor bump and goes in the changelog's *Changed* part.

## 3. Check

```sh
export VCPKG_ROOT=~/.local/share/vcpkg
cmake --preset release --fresh && cmake --build --preset release && ctest --preset release -LE load
appstreamcli validate --no-net resources/linux/org.pulseplayer.Pulse.metainfo.xml
packaging/rpm/build-rpm.sh          # builds the RPM and runs the tests in %check
```

The metainfo's screenshots are the files of `docs/screenshots/`, read from the `main` branch by URL: push them **before** a software centre needs them,
and replace them when the look changes (the two present were rendered off-screen, see ADR-0052).

## 4. Tag and publish

```sh
git tag -a vX.Y.Z -m "PULSE X.Y.Z"
git push origin main vX.Y.Z
```

1. The **Windows package** workflow builds the installer and the portable zip for the pushed tag; download both artifacts from the run page.
2. On GitHub, *Releases ▸ Draft a new release* for the tag; paste the section of `CHANGELOG.md`; attach the installer, the portable zip, the RPM, and a `SHA256SUMS`
   file made with `sha256sum Pulse-* pulse-player-*.rpm > SHA256SUMS`. Say in the notes that the Windows files are **not signed**.
3. Download the installer from the release and install it once on a clean Windows profile (QA §7).

## 5. Not done, and what each needs

| | Needs |
|---|---|
| Code signing (Windows) | a certificate (paid, or Azure Trusted Signing); then `signtool` in the workflow, on both `pulse.exe` and the installer |
| winget / Scoop / Chocolatey | a signed, hosted release URL and a manifest in their repositories |
| Flathub | an application id under a domain the project owns, `io.github.patboudrum.Pulse` for a GitHub project (changes the `.desktop` file, MPRIS name, AppUserModelID, metainfo and the manifest), a tagged source archive in the manifest instead of a local tree, and a pull request to `flathub/flathub` |
| Copr / RPM repository | a Copr project fed from the spec; the RPM is unsigned until then |
| Windows on ARM | a vcpkg `arm64-windows` build, a Qt ARM64 kit and a runner |
| Updater | not planned: there is no network call the user did not ask for |
