# Contributing

- Read [AGENTS.md](AGENTS.md): layout, conventions, hard rules.
- **Never add game files**, art or text from the game, decompiler output, or anything derived from them, also not in
  issues. Describe formats and addresses in your own words. `packaging/check_repository.py` checks tracked files.
- Do not copy code from projects without a licence. Record the origin and licence of reused code in
  [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
- State how you know something: address and bytes, measurement, or "hypothesis".
- Behaviour that differs from the original belongs behind an option that Classic mode leaves off.

Before a pull request:

```sh
scripts/build.sh
scripts/build.sh --clang
shellcheck packaging/*.sh packaging/container/*.sh scripts/install-deps.sh scripts/build.sh
```

Tests use synthetic data. A test that needs the game or a GPU skips itself without them; a skipped test is never
reported as passed.

For a bug report, give the distribution, kernel, GPU and driver, the version from `--version`, and the log from
`~/.local/state/pizza2-native/logs`.
