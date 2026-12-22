description: Update HANDOFF.md and TODO.md before clearing session context

Prepare a clean session handoff so work can resume immediately after /clear (including with Sonnet):
1. Check git status -s and git diff --stat to confirm which files were modified in this session.
2. Update HANDOFF.md concisely (keep under ~80 lines) with:
	• Current Status: What was completed and verified (including latest make build / make amiga-bench results if run).
	• Key Technical Findings: Verified addresses, register/hardware behavior, or dead ends ruled out—so they aren't re-investigated.
	• Exact Next Step: The specific file, function, and action to execute first in the next session.
3. Update TODO.md (top folder, not in git) to mark completed items and reflect any newly discovered tasks.
4. Confirm both files are saved and summarize the next step in 3 bullet points so I can safely run /clear.

