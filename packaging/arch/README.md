# Arch Linux package

`PKGBUILD` builds the latest commit as `colorcherrypick-git`. It clones this repository, builds with Arch's own flags, runs the
whole test suite in `check()` (headless, no keyboard needed) and installs the program, its desktop entry, icon, licence and the
udev rule under `/usr`. The test harness and the simulated keyboard are not part of the package.

## Build and install it yourself
```
git clone https://github.com/switchboy/ColorCherryPick.git
cd ColorCherryPick/packaging/arch
makepkg -si
```
Then replug your keyboard once: the udev rule gives your session access to its control interface.

## For the maintainer: publishing and updating on the AUR
The AUR package is a git repository holding `PKGBUILD`, `colorcherrypick.install` and `.SRCINFO`.
```
git clone ssh://aur@aur.archlinux.org/colorcherrypick-git.git aur-colorcherrypick-git
cp PKGBUILD colorcherrypick.install aur-colorcherrypick-git/
cd aur-colorcherrypick-git
makepkg --printsrcinfo > .SRCINFO     # after any change to the PKGBUILD or when pkgver is bumped
git add . && git commit -m "update" && git push
```
`pkgver()` computes the version from the repository, so a `-git` package needs no change for new commits; refresh `pkgver` and
`.SRCINFO` now and then. When a release is tagged, a stable `colorcherrypick` package can use the tag's tarball instead.
