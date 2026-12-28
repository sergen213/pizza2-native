# Security

## Reporting

Report vulnerabilities privately: on the project's GitHub page open **Security**, then **Report a vulnerability**.
Do not open a public issue for them. Reports about the newest version are the useful ones; there are no maintained older
versions.

## What to know

- No code of the original game runs; data is read out of `fastfood2.exe`, when its SHA-256 is known.
- The GOG installer is never executed. innoextract unpacks it as a separate process. Names that lead outside the
  destination are refused, and every file is checked before the import is completed.
- Saved games are read in the way of 2001, with few checks. The format was not made for hostile files: **open only saves that you trust.**
- The program uses the network in two cases only, and never by itself:
  - You click "Download enhanced pictures" in the launcher. It then gets one file from this project's releases on GitHub, over `https://` only. Nothing is
    installed unless size and SHA-256 are the ones that the program knows, and names that lead outside the destination are refused.
  - You let a language model play computer players ([docs/llm-opponent.md](docs/llm-opponent.md)). Then it talks only to the server that you entered; its
    answers can only choose among moves that the game offers, and each is checked.
- `scripts/install-deps.sh` and the packaging scripts download pinned files and check their SHA-256.
- `packaging/content_gate.py` and `packaging/check_repository.py` keep game files out of packages and the repository.
