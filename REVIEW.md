# Review rules

Follow `CONVENTIONS.md` and `AGENTS.md`. Report a violation even when the code works.

## Block the change for

- A public API change that does not start in `idl/`, or breaks callers without a version change.
- Data races, use after free, double release, or unclear ownership across the FFI boundary.
- Input from callers or files (JSON, paths, enum values) used without validation.
- An error that is swallowed or replaced by a default.
- A secret, key or token in code, logs or workflow output.
- A workflow with more permissions than it needs, an action not pinned to a commit, or untrusted
  input expanded inside a shell step.
- A new dependency or download without a pinned version and, where possible, a checksum.

## Ask for

- A test that would fail without the change, including the negative case.
- Documentation updated in the same change as the behavior.
- Claims in the description backed by a command; anything not run said to be not run.
