---
description: Resume work cleanly from HANDOFF.md after /clear
---

Resume the current task with minimal context overhead:
1. Read HANDOFF.md in full.
2. Check that it is still true: `git status -sb`, `git log --oneline -3`, `git fetch`, and
   `gh pr list --state all --limit 5` (was the last PR merged since?). Where they differ, git and GitHub are right: say
   so and correct HANDOFF.md.
3. Read only the specific files and line ranges needed for the "Exact next step" in HANDOFF.md (do not preload unrelated
   docs/ files or large assembly files).
4. Briefly confirm the active step in 2-3 lines and begin it immediately. If HANDOFF.md leaves the choice to René, list
   the options and ask instead.
