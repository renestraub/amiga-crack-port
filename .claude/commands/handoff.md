---
description: Update HANDOFF.md and TODO.md before clearing session context
---

Prepare a clean session handoff so work can resume immediately after /clear (including with Sonnet):
1. Check `git status -s`, `git diff --stat` and `git log --oneline origin/v2..HEAD` to confirm what this session changed
   and what is not pushed. Check the PRs the session touched: `gh pr list --state all --limit 5`.
2. Update HANDOFF.md concisely (keep it under 80 lines) with:
   - Current status: what was completed and verified (with the latest `make build` / `make amiga-bench` results if run),
     the branch checked out, the open PRs.
   - Key technical findings: verified addresses, register / hardware behaviour, dead ends ruled out, so they are not
     investigated again.
   - Exact next step: the specific file, function and action to execute first in the next session. Include work René
     approved that is not finished yet.
3. Over 80 lines: take out old entries. Merged PRs are in their PR descriptions and `git log -p -- HANDOFF.md`; move a
   finding that stays true to the doc in `docs/` it belongs to. Checks and release steps are in `docs/WORKFLOW.md`:
   point there, do not repeat them.
4. Update TODO.md (top folder, not in git): finished items to the top of "## Done (log)", add newly found tasks.
5. Confirm both files are saved and summarize the next step in 3 bullet points so I can safely run /clear. Do not commit
   unless I ask.
