# Repository branch, tag, and release policy

The default branch `master` is the current integration line. Topic branches
may be removed **from the remote** after their commits are confirmed to be
ancestors of `master` and no open pull request needs them. Local branches,
worktrees, uncommitted files, and private diagnostics are separate and must not
be removed by that cleanup. An unmerged branch requires review of its unique
commits, not an automatic merge or deletion.

Published version tags and release assets are historical records. Do not move
tags, replace files attached to an existing release, or rewrite release bodies
as a cosmetic cleanup. Display-title normalization is allowed when it does
not change the tag, body, assets, or latest-release designation. New stable
packages require a separately verified tagged build and release gate; routine
documentation changes do not create another version or release.

Use [Latest](https://github.com/GimoXagros/GameYob/releases/latest) for the
stable DS/DSi build and [Releases](https://github.com/GimoXagros/GameYob/releases)
for the full release history. Selected builds through v0.5.10 remain in
[`old_releases`](../../old_releases), and the
native 3DSX archive remains in [`backup/3dsx`](../../backup/3dsx). See
[BUILDING.md](../../BUILDING.md) for current build checks and
[CONTRIBUTORS.md](../../CONTRIBUTORS.md) for historical attribution.

## 2026-12-20 remote branch cleanup record

All six topic heads below were ancestors of `master` at
`848b4ed56ca4176105b0e01f3037e76d2484cf77`. There were no open pull requests.
Only remote topic refs were removed. To recover one, create a branch at its
recorded commit. The 11 published tags and their matching releases were retained.

The [v0.5.2-ko.1 tag](../releases/v0.5.2-ko.1.md) preserves a build based on
upstream v0.5.2 outside the current `master` ancestry. It is not a stale branch.
The [v0.5.4-ko draft](../releases/v0.5.4-ko.md) has no published tag or release.

| Former remote branch | Last verified commit |
| --- | --- |
| `art/launcher-icon-v0512` | `c92615f5a1cb6064ab6b0eafb3174dfcc04d15db` |
| `fix/rtc-mbc3-validation` | `7e8c423674cf05e11dfa12238842c021f306100c` |
| `integration/scaling-docs-20261116` | `1354daa5d49c99b8ed9ba28b7e9b5bad0e9986e1` |
| `release/blocksds-rumble-v0.5.13` | `12d715a0fd1f7abb77eefeba4307c2243338da16` |
| `release/launcher-icon-0512` | `273802e689e05985d6e395f844fb97e1a5c46789` |
| `release/rtc-v0.5.12` | `4d0416a19255881d2beffe58e961da2ead963521` |

## 2026-10-02 remote branch cleanup record

All three removed remote topic heads were freshly fetched and verified as
ancestors of `master` at `55a4a867e9b2a70355a84ce8afc5e863ba3657b6`.
The exact former heads are recorded for recovery; local branches and worktrees
were not deleted:

| Former remote branch | Last verified commit |
| --- | --- |
| `feature/sgb-host-runtime-next` | `bde82c1fa3dada826d43e5b6d7ef9a9a180d7a82` |
| `fix/rom-reload-lifecycle-stability` | `763f6bfab8d7f3bed164976277516954141c1618` |
| `fix/sgb-printer-video-prerelease` | `ce755b90beb468546182432ceecb977f76ce2179` |

The v0.5.5-ko, v0.5.3-ko, and v0.5.2-ko.1 release **display titles** were
normalized to `GameYob v0.5.x`; their tags, release bodies, and assets were
checked unchanged. All eight release/tag pairs published at that time
were retained. This was housekeeping, not a new build.
