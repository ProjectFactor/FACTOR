# FACTOR GUI payment URI migration

The FACTOR Qt wallet generates and accepts `factor:<address>` payment links. An optional `amount` is denominated in FACT with at most eight decimal places; `label` and `message` use the existing URI parameter format. For example: `factor:bcrt1qmevj8zfx0wdvp05cqwkmr6mxkfx60yezwjksmt?amount=1.25` on regtest.

`bitcoin:` links are rejected, even when the Base58 address bytes overlap with FACTOR's address encodings. Replace old payment links, QR codes, and OS URI handler registrations with `factor:`. This is a wallet interface change; chain address encodings and consensus rules are unchanged.

The Qt settings application name is now `FACTOR-Qt` under the `FACTOR` organization. Existing GUI preferences stored under Bitcoin's application name are not automatically imported. Wallet files and node data directories are unaffected.

Linux autostart entries now use `factor.desktop` (or `factor-<network>.desktop`). Review any old Bitcoin-named autostart entry from a previous FACTOR GUI installation yourself; the new GUI does not remove it because it could belong to Bitcoin Core.

Inherited Bitcoin translation catalogs are excluded from FACTOR GUI builds until their network and currency text has been reviewed and translated. The GUI uses the updated English source text in the meantime.

The app icon is derived from the official [FACTOR Brand Assets](https://projectfactor.io/factor-brand) icon. The SVG source and generated PNG, ICO, and ICNS files are stored in `src/qt/res/icons/`.
