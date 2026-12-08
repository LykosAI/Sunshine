# sunshine-lykos

Arch package for the LykosAI Sunshine fork: builds branch `lykos-integration` from GitHub with NVENC
through CUDA and installs to `/usr` like `sunshine-bin` (binary, web UI assets, the user service
`app-dev.lizardbyte.app.Sunshine.service`, the desktop files including the KWin permission file, udev
rules). It provides `sunshine` and replaces `sunshine-bin`.

`pkgver` is the upstream release the branch is based on plus the commits on top
(`2026.914.233613.r23.g1a2b3c4d`), so it sorts above the `sunshine-bin` of the same release.

## Install with paru

paru clones a PKGBUILD repository's default branch, and this file lives on `lykos-integration`, so
point paru at a local checkout:

```bash
git clone --branch lykos-integration --single-branch https://github.com/LykosAI/Sunshine.git ~/src/sunshine-lykos
```

`~/.config/paru/paru.conf`:

```ini
[sunshine-lykos]
Path = ~/src/sunshine-lykos/packaging/linux/Arch/sunshine-lykos
```

```bash
paru -S sunshine-lykos      # removes sunshine-bin (conflicts)
systemctl --user daemon-reload
systemctl --user restart app-dev.lizardbyte.app.Sunshine.service
```

Update to the current `lykos-integration` head (the build always clones the branch from GitHub):

```bash
git -C ~/src/sunshine-lykos pull
paru -S --rebuild sunshine-lykos
systemctl --user restart app-dev.lizardbyte.app.Sunshine.service
```

Without paru: `cd ~/src/sunshine-lykos/packaging/linux/Arch/sunshine-lykos && makepkg -si`.

## Back to sunshine-bin

```bash
paru -S sunshine-bin        # removes sunshine-lykos (conflicts)
systemctl --user restart app-dev.lizardbyte.app.Sunshine.service
```

Your configuration in `~/.config/sunshine` is untouched either way.
