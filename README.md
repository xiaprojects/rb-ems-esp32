# rb-ems-esp32

ESP32-S3 port of the RB-04 Engine Monitoring System sensor layer. See [CLAUDE.md](CLAUDE.md),
[docs/PLAN.md](docs/PLAN.md) and [docs/requirements/](docs/requirements/README.md).

```sh
make test     # host tests of ems_core (no hardware, no ESP-IDF)
make build    # ESP-IDF build for esp32s3
make ci       # fmt-check check-core test-asan build
```

## Board variants

The DevKitC-1 **v1.1** has its RGB LED on GPIO 38. That is CS-B2 (`cht4`) on bank B. Move it to
GPIO 48 in `config/ems.json` (`"gpio": 48` on the `cht4` entry): no firmware change is needed.
GPIO 48 is also the status LED pin, so with this config the status task skips the LED and logs
a warning.

## License

RB-Avionics is open source and open design. This repository is dual-licensed by XIAPROJECTS SRL:

1. **GNU Affero General Public License v3.0** (`AGPL-3.0-only`): the community edition, free for all
   builders and personal use. The full text is in [LICENSE](LICENSE). If you distribute this software or a
   modified version, or let others use a modified version over a network, you must offer them its
   complete source code under the same licence.
2. **Commercial licence** from XIAPROJECTS SRL, for products and services that cannot meet the
   AGPL-3.0 terms, for example closed-source devices, firmware or services. Ask through
   [www.rbavionics.com](https://www.rbavionics.com) or the [Discord community](https://discord.gg/G4u6kjmrUG).

Copyright © 2025-2026 XIAPROJECTS SRL.
