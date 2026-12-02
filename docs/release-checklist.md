# Release checklist (WP09 AC6)

Run for every release, in this order. The process around it is in
[development-process.md](development-process.md).

1. All issues of the release are closed, and their `[HW]` checks are recorded on them.
2. `version.txt` is bumped (semantic version, no `v`). Commit: `Release: v<version> #N`.
3. `make ci` is green on a clean checkout (`make clean && make ci`).
4. Tag and push: `git tag v<version> && git push origin v<version>`.
5. Collect the artifacts from the CI run of the tag: `rb-ems-esp32.bin`, `bootloader.bin`,
   `partition-table.bin`, `storage.bin`, plus `flash_args` for the update script.
6. Compute `sha256sum` of every file into `SHA256SUMS`.
7. `gh release create v<version> <files> SHA256SUMS --notes-file <notes>`. The notes list the
   closed issues and the protocol version (`"v"` in link-protocol.md).
8. The RB-01 update script (rb-ems-go `link/flash-node.sh`, REQ-SYS-002) takes this release's
   tarball: verify it still matches the layout (`@flash_args`).
