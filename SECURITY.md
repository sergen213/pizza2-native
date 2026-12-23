# Security

## Reporting

Report vulnerabilities privately: on the project's GitHub page open **Security**, then **Report a vulnerability**.
Do not open a public issue for them. Reports about the newest version are the useful ones; there are no maintained older
versions.

## What to know

- The original game program runs with your user rights, **without a sandbox**. Its 32-bit code shares the process with the
  native program. Only executables with a known SHA-256 are started.
- The GOG installer is never executed. innoextract unpacks it as a separate process. Names that lead outside the
  destination are refused, and every file is checked before the import is completed.
- Saved games are read by the original code from 2001. It was not written for hostile files: **open only saves that you
  trust.**
- The program does not use the network. `scripts/install-deps.sh` and the packaging scripts download pinned files and check
  their SHA-256.
- `packaging/content_gate.py` and `packaging/check_repository.py` keep game files out of packages and the repository.
