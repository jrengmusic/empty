# DEBT.md

**Purpose:** Inter-sprint ledger of debts — bugs, nitpicks, friction observed during usage. Drained by sprints via `/pay` (CONDUCTOR planning) and `/log` (hygiene drain). **JRENG = paid in full, cash. No triage.**

**Format:** Each entry uses **O / D / E** articulation — Observation, Divergence, Expectation. IDs are UTC timestamps (`DEBT-YYYYMMDDTHHMMSS`). Newest entries at top. Add via `carol debt add`.

**Lifecycle:** Created lazily on first `carol debt add`. Entries appended via interactive prompt. Entries removed by `carol debt clear <id>` (called by `/log` hygiene step after SPRINT-LOG receipt is written). Survives `carol reset` — debts persist across protocol resets.

---





## DEBT-20261105T000000

**Observation:** PLAN-1 adds Windows WIC decoders (`jam_ImageLoader_windows.cpp`) with `jam::ScopedComInitialiser` on a pool thread. It also adds MSYS2 `/c/Users/x` path conversion, `eve` on `PATH` in MSYS2 zsh, and `powershell_integration.ps1`.
**Divergence:** ARCHITECT: "and also implement for windows. runtime test still need to be tested when i get to windows. add to DEBT." Windows builds now succeed and MSYS2 zsh runs, but WIC `eve preview` and Windows keyboard focus checks remain unverified.
**Expectation:** On Windows, run `fzf --preview 'eve preview {}'` with PNG, JPEG, and GIF in MSYS2 zsh and PowerShell. Confirm images display in the preview box and text files show none. Confirm keyboard focus: `ctrl+f` typing without a click, `escape` back to terminal, app switch and return, combo box menu, and settings sheet.

---




