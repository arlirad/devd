# devd

`devd` loads kernel modules when the kernel reports a device that no driver
took. It is the userspace policy layer of the Astia device model: the kernel
publishes facts over netlink, `devd` decides which module to load.

## Manifests

Every loadable module keeps a `module.yaml` next to its sources in the kernel
tree, and the image installs them under `/mod` beside the `.km` files. `devd`
parses them with the YAML subset in `libastiautils`:

```yaml
name: nvme
load: nvme.km
autoload: true
priority: 0
depends:
  - blk
match:
  - bus: pci
    class: 0x01
    subclass: 0x08
    prog-if: 0x02
```

`name` must equal the file stem. `load` defaults to `<name>.km`, `autoload` to
true and `priority` to 0. `match` entries are alternatives: omitted PCI fields
are wildcards, and `modalias` is a glob that cannot be combined with structured
fields. A module without a match is never autoloaded.

The defaults are `/mod` for both the manifests and the module files; `-i` and
`-m` override them.

## Events

`devd` binds a netlink socket to `ASTIA_NL_DEVD_GROUP`, requests the snapshot
of devices that are currently unhandled (`ASTIA_NL_DEVD_GET_DEVICES`) and then
blocks for `ASTIA_NL_DEVD_EVENT` messages. A message body is
`astia_nl_device_event` followed by NUL-terminated `key=value` attributes.

For each device it picks the highest-priority autoload module whose match
record fits, loads the dependencies first and calls `modopen()` on the module
file. The kernel retries the device after the module entrypoint returns, so
`devd` never binds anything itself.

## Build and test

`build.sh` compiles against the Astia sysroot produced by the integration
tree. The host tests need a C compiler and an astiautils checkout with the
YAML parser:

```sh
ASTIAUTILS_DIR=/path/to/astiautils sh tests/run.sh
```
