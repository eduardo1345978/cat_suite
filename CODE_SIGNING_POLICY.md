# Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by [SignPath Foundation](https://signpath.org/).

## What is signed

Only Windows binaries of Cat Suite published in this repository's
[Releases](https://github.com/eduardo1345978/cat_suite/releases) – `Cat-Suite-Setup.exe` and the
Cat Suite plug-ins and apps inside the release zips – built by GitHub Actions
([`build-windows.yml`](.github/workflows/build-windows.yml)) from the source code in this repository.
Nothing built outside these workflows, and no third-party binaries on their own, are signed.

## Team roles

| Role | Members |
|---|---|
| Committers and reviewers | [eduardo1345978](https://github.com/eduardo1345978) |
| Approvers (approve every signing request) | [eduardo1345978](https://github.com/eduardo1345978) |

All team members use multi-factor authentication on GitHub and SignPath.
Contributions from people outside the team are reviewed by a committer before they are merged.
Every signed release is approved manually.

## Privacy policy

This program will not transfer any information to other networked systems unless specifically
requested by the user or the person installing or operating it, with these exceptions:

- **Cat Suite Setup** contacts GitHub (`api.github.com`, `github.com`) to find and download updates.
- **Cat Ocean** connects to YouTube only when the user starts a live stream; the stream key is used
  only for that connection.
- **Cat Box network link / Cat Link** sends audio and control data only to devices the user connects.

Cat Suite does not collect or send any personal data or usage statistics.

## Uninstallation

Cat Suite can be removed with Cat Suite Setup or in Windows *Settings → Apps*.
