# Security

## Report a weakness

Please do not open a public issue. Use "Report a vulnerability" on the Security page of the repository on GitHub. Say which
version you use, and how the weakness can be shown. Only the newest version gets corrections.

## What protects you

- The window and the service run as you and refuse to run as root.
- One small program runs as root, only while it is needed. It has eight fixed calls, asks polkit for each, takes no path and no
  command, writes no file and has no network.
- Looking at protected details and ending a process of another user are two separate permissions, and "Lock" gives them back.
- The app cannot reach the internet, saves no measurement and sends nothing.

What an attacker could try, what stops it and what stays possible: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), "Security".
