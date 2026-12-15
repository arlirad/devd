# devd

`devd` loads kernel modules when the kernel reports a device that no driver
took. It is the userspace policy layer of the Astia device model: the kernel
publishes facts over netlink, `devd` decides which module to load.

## Index

`devd` never parses YAML. Each loadable module keeps a `module.yaml` next to
its sources in the kernel tree; the kernel build validates them with
`tools/devd_manifest.py` and compiles one line-oriented index:

```
# astia devd index v1
module name=nvme load=nvme.km autoload=1 priority=0 depends=
match name=nvme bus=pci class=0x01 subclass=0x08 prog-if=0x02
```

`module` records name the module file, whether it may be autoloaded, its
priority and its dependencies. `match` records are alternatives attached to a
module: omitted PCI fields are wildcards, and `modalias=` is a glob used when
the kernel reports a modalias instead of structured fields.

The default paths are `/mod/devd.index` and `/mod` for the module files;
`-i` and `-m` override them.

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
tree. The host tests in `tests/run.sh` only need a C compiler:

```sh
sh tests/run.sh
```
