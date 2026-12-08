# LykosAI fork

Builds of this fork carry LykosAI's changes on top of an upstream Sunshine release.

## Version

A build from any branch except `master` reports the upstream release it is based on, with the
fork commit as build metadata:

```
2026.914.233613+lykos.1a2b3c4d
```

- The release part is the nearest tag matching `v<year>.<month><day>.<time>` reachable from
  `HEAD` (`git describe --tags --abbrev=0`), without the `v`.
- `+lykos.<commit>` is the short hash of `HEAD`. A tree with uncommitted changes ends in `.dirty`.
- Without a reachable release tag (a shallow clone without tags) the version falls back to
  upstream's `0.0.0-<commit>`. CI builds that set `BRANCH` and `BUILD_VERSION` use
  `BUILD_VERSION` as before.

The web UI compares only the release part (`SunshineVersion.parseVersion` drops everything from
the first `-` or `+`), so the update notice appears only for an upstream release newer than the
one the fork is based on. The fork commit is never compared: rebasing the fork onto a new upstream
release is what moves its version forward.
