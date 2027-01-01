# Versions, branches and releases

## Which version is which

| Question | Answer |
|---|---|
| What is the current release? | the newest tag `vX.Y.Z`, shown on GitHub under "Releases" |
| What is being worked on? | the branch `dev`; its version ends in `~dev` in the package and `-dev` on screen |
| Which version do I run? | `argussweepctl --version`, or "About" in the window |
| Which versions get corrections? | only the newest release: [SECURITY.md](../SECURITY.md) |

## Version numbers

`MAJOR.MINOR.PATCH`, as in [Semantic Versioning](https://semver.org).

| Part | Goes up when | Example |
|---|---|---|
| MAJOR | something others rely on changes or is removed: a bus name or method, the id of a reading, the order of `--raw` columns, a command or option of `argussweepctl`, the name of a setting | 1.4.2 → 2.0.0 |
| MINOR | something new, and everything old still works | 1.4.2 → 1.5.0 |
| PATCH | only faults are corrected | 1.4.2 → 1.4.3 |

A part that goes up sets the parts after it to 0.

The number is written once, in `cmake/Product.cmake`:

| Line | On `dev` | On `main` |
|---|---|---|
| `PRODUCT_VERSION` | the next release, such as `1.1.0` | the release |
| `PRODUCT_VERSION_STAGE` | `dev` | empty |

Debian sorts `1.1.0~dev` before `1.1.0`, so the release installs over a development package as an upgrade.

### When the number changes

Not with every commit. The number on `dev` names the next release, and changes only at these moments:

| Moment | `PRODUCT_VERSION` on `dev` becomes | After releasing 1.4.0 |
|---|---|---|
| right after a release | the next PATCH | 1.4.1 |
| the first new feature is merged | the next MINOR | 1.5.0 |
| the first change that breaks something others rely on is merged | the next MAJOR | 2.0.0 |
| a fault is corrected | no change: the next release already counts it | |

It only goes up. A release with new features and fault corrections together is a MINOR release; one with corrections only is
a PATCH release. A `hotfix` branch raises the PATCH of the release on `main` itself.

## Branches

| Branch | Holds | Starts from | Merged into |
|---|---|---|---|
| `main` | released code only; each release on it is tagged. The default branch, so a plain clone gets the stable program | | |
| `dev` | the next release, always building and passing the tests | `main`, once | `main`, at a release |
| `feature/<name>` | one new thing | `dev` | `dev` |
| `fix/<name>` | one fault that can wait for the next release | `dev` | `dev` |
| `hotfix/<X.Y.Z>` | a fault that cannot wait | `main` | `main`, then `dev` |

Names are lower case with hyphens, and say what changes: `feature/live-view`, `fix/top-first-reading`, `hotfix/1.0.1`.
A short-lived branch is deleted after it is merged. Nothing is committed straight to `main`.

## Every change

1. Branch from `dev`.
2. One purpose for each branch, with a test that fails without the change.
3. Add a line for users under "Unreleased" in `CHANGELOG.md`, when they can notice the change.
4. Commit messages: a first line `component: what changes`, at most 72 characters ("cli: wait for the second reading in
   top"), then an empty line and the changes as a list. The component is the folder that changes most, or `argussweep` for
   a change of the whole program.
5. `scripts/test.sh` passes; for the window, also `tests/run-app-tour.sh`. Then merge into `dev`.

## When `dev` becomes a release

A release is made when what it holds is ready, not on a date. Ready means all of these:

- [ ] The tests pass on GitHub for the commit to be released.
- [ ] The four runs of `tests/run-app-tour.sh` from the README report no problem.
- [ ] The package installs over the previous release on a real computer, and the window and `argussweepctl top` show values.
- [ ] After a change to the helper or "Unlock": `tests/unlock-vm.sh` passes.
- [ ] `CHANGELOG.md` says everything a user will notice, and `docs/screenshots/` shows the window as it is.
- [ ] No open fault that shows a wrong value, loses data or weakens security.

A fault of that last kind in a released version does not wait: it gets a patch release of its own.

## Making a release

Here for `1.1.0`.

```sh
# 1. on dev: PRODUCT_VERSION 1.1.0 and an empty PRODUCT_VERSION_STAGE; "Unreleased" in CHANGELOG.md becomes "1.1.0"
git commit -a                              # "argussweep: release 1.1.0", and the changes as a list
git push origin dev                        # wait for the tests on GitHub to pass
# 2. main moves to that commit, without a merge commit, and it is tagged
git switch main && git pull
git merge --ff-only dev
git tag -a v1.1.0 -m "Argussweep 1.1.0"
# 3. the package, built from the tag
scripts/package.sh && (cd dist && sha256sum argussweep_1.1.0_amd64.deb > SHA256SUMS)
# 4. publish
git push origin main v1.1.0
```

5. On GitHub, draft a release for the tag: the changelog's lines as text, the `.deb` and `SHA256SUMS` as files.
6. Open the next version: `git switch dev`, set `PRODUCT_VERSION 1.1.1` and `PRODUCT_VERSION_STAGE dev`, add an empty
   "Unreleased" to `CHANGELOG.md`, commit "argussweep: start 1.1.1".

## A patch release that cannot wait

```sh
git switch -c hotfix/1.0.1 main
# correct the fault with its test; PRODUCT_VERSION 1.0.1; a "1.0.1" section in CHANGELOG.md
git switch main && git merge --ff-only hotfix/1.0.1 && git tag -a v1.0.1 -m "Argussweep 1.0.1"
# package and publish as above, then give dev the correction too:
git switch dev && git merge main
```

In that last merge `cmake/Product.cmake` conflicts: keep the lines of `dev`.

## Rules for releases

- A published tag is never moved or used again. A wrong release is followed by a new patch number.
- A released package is never replaced under the same name.
- Going back: install the older `.deb` from its release with `sudo apt install --allow-downgrades ./argussweep_X.Y.Z_amd64.deb`.

## Settings of the repository on GitHub

To be set by its owner: protect `main` (the check "Tests" must pass, no forced push, no deletion) and protect tags `v*`.
`main` stays the default branch.
