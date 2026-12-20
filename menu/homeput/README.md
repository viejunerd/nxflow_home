# nx2-home

`nx2-home.nro` puts the games' icons on the HOME menu of a Switch 2. nx2-flow has it inside (`source/homeput_nro.S`), writes it
to `/nx2-flow/nx2-home.nro` and starts it from a game's options (Library, **HOME icon**).

It is a program of its own, not part of nx2-flow's, under the GPL-2.0-only:

- [SeedSwap](https://github.com/Hinoaaaaaf212/SeedSwap) 1.11.0 (`cc9a33c`), which installs the title. Its installer, its signature
  patch plugin and its handling of keys are used as they are.
- The package maker of [SW2 NRO Forwarder](https://github.com/ImDella/sw2-nro-forwarder) 1.1.1 (`cf3ae09`), by ImDella.
- [ounce-hbloader](https://github.com/ouncebrew/ounce-hbloader) (`36b31e8`, ISC) with that project's patch, as the program in
  each title. Changed: leaving the last program goes back to HOME.

Its source is in [`nx2-home/`](../../nx2-home): SeedSwap's tree with what was added for this (the list is in its README). Built
with devkitA64, libounce 20261127 or newer and the kaiHEN library:

```sh
make -C nx2-home/forwarder/hbloader/switch2 -f Makefile.clean
cp nx2-home/forwarder/hbloader/build/clean/main nx2-home/seedswap/forwarder/loader_main
make -C nx2-home/seedswap && cp nx2-home/seedswap/seedswap.nro menu/homeput/nx2-home.nro
```
