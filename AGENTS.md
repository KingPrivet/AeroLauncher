# Aero Launcher — mandatory regression review

**Every reviewer starts every review by looking for new regressions.**
This applies to every change, including fixes, build scripts, packaging, UI and documentation.
It is not enough to verify that the reported bug disappeared.

1. Before reviewing implementation details, identify the exact base and candidate commit, affected behaviours, call sites and users of the old behaviour. Record what must keep working.
2. After implementation, require two independent reviews, neither by the author. Each reviewer writes an initial assessment without seeing the other review first. Each must check for regressions in the diff and adjacent paths, including failure, cancellation, retry, existing installs and previously saved data.
3. For each changed behaviour, supply evidence: a focused regression test or, if automation is infeasible, a repeatable scenario with expected and observed results. Distinguish source inspection from executed tests. Check all affected platforms and package/upgrade paths. Never use real user worlds for destructive tests.
4. Report findings with severity, location, user impact and reproduction. If no regressions were found, state coverage and untested areas. Silence, skipped checks and an unverified assumption are not a pass.
5. Block approval, merge and release on a new regression, unresolved data-loss risk, or failed/missing required checks. After fixes, repeat the independent reviews against the new candidate; prior approvals apply only to the reviewed revision. Record the two results, test status and residual risks in the review record.

See CONTRIBUTING.md and the pull request checklist. No release from a dirty working tree or failed pipeline.
