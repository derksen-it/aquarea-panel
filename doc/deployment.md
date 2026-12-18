# Upload firmware and automate deployment

[Heisha Panel](../README.md)

## Upload from a terminal

[Build the firmware](build.md) first. Run the command for your board from
the repository root, replacing the example IP with your panel address.
For a browser upload, follow [Update over Wi-Fi](install.md#update-over-wi-fi).

```bash
./tools/upload.sh p4 192.168.1.50
./tools/upload.sh s3 192.168.1.51
```

The script uploads the existing build and defaults to P4 if you omit the
profile. If the transfer stops early, check the panel’s active slot and
readiness before trying again.

## Deploy a release with GitHub Actions

The [build workflow](../.github/workflows/build.yml) uses a self-hosted runner.

Pushes and manual runs on `main` run desktop tests and build both panel
firmware images. To deploy a commit already on `main`, push a release tag
in the form `vMAJOR.MINOR.PATCH` (for example, `v0.2.0`) or select that tag
for a manual run.

The self-hosted Linux runner verifies that the tag points to the checked-out
commit and that the commit belongs to the history of `main`. Once the desktop
tests and both firmware builds pass, the runner builds, installs and launches
the Android app and updates the S3 and P4 one at a time. An offline tablet
does not block panel updates. If one panel is offline, the workflow still
attempts the other update.

On the runner, put each panel's IPv4 address on one line in its own file.

| Panel | Address file | Example |
| --- | --- | --- |
| S3 | `~/Projects/etc/heisha-panel/s3` | `192.168.1.51` |
| P4 | `~/Projects/etc/heisha-panel/p4` | `192.168.1.50` |

Keep these files outside Git and reserve the addresses on your DHCP server.
The runner needs `curl`, `jq` and HTTP access to both panels on the trusted LAN.
To deploy an existing build manually, use `./tools/deploy-panel.sh s3` or
`./tools/deploy-panel.sh p4`.

Each job checks the panel type and readiness, uploads once, then waits up
to two minutes for the other OTA slot to report a successful startup. If a
job fails, check that panel before rerunning the failed job.

See [Wireless installation](android.md#wireless-installation) for the tablet
address and ADB pairing instructions.
