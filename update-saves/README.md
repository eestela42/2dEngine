# Saved updates

One file per big update: what was found, what changed, and the commit of each step.

| update | about |
|---|---|
| [2026-12-23-cleanup.md](2026-12-23-cleanup.md) | values written twice, parts that depend on each other, unused code |

```
git show <commit>            what a step changed
git revert <commit>          undo a step
git show <commit>^:<file>    a file as it was before a step
```
