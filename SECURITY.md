# Security

What the program does with privileges, so you can judge it:
- It runs as your user. Nothing runs as root; `make install` is the only step that needs `sudo`, and it does not compile.
- It opens one hidraw node: interface 1 (the vendor control interface) of a supported Cherry keyboard. The installed udev
  rule (`70-cherry-rgb.rules`, generated from the model table) lets your logged-in session open exactly those nodes. It does
  not open the keyboard interface that carries your keystrokes and grants no raw USB access.
- Interface 1 also carries a few keyboard related reports (media keys and similar). Any program of your session can read
  them once the rule is installed. The app itself skips them unread.
- It makes no network connections. It reads and writes small files under `~/.config/ColorCherryPick/`.

Please report a vulnerability privately through GitHub's "Report a vulnerability" option on the repository's Security tab,
not in a public issue.
