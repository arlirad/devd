#!/bin/sh
# Build devd against the Astia sysroot provided by the libc package.
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
sysroot=${ASTIA_SYSROOT:-/tmp/astia-zsh-build/sysroot}
crt0=${ASTIA_CRT0:-$sysroot/lib/crt0.o}
clang=${CLANG:-clang}
target=${ASTIA_TARGET:-x86_64-unknown-elf}
out=${DEVD_BUILD:-$root/build}

resource_dir=$($clang --target="$target" -print-resource-dir)
builtins=$resource_dir/lib/linux/libclang_rt.builtins-x86_64.a

mkdir -p "$out/obj" "$out/bin"

for source in devd.c match.c module.c netlink.c rules.c; do
    $clang --target="$target" -ffreestanding -fno-builtin -fPIE \
        -fno-stack-protector -fno-asynchronous-unwind-tables -mno-red-zone \
        -nostdinc -isystem "$resource_dir/include" -isystem "$sysroot/lib/include" -isystem "$sysroot/include" \
        -I"$root" -Wall -Wextra -Werror \
        -c "$root/$source" -o "$out/obj/${source%.c}.o"
done

# devd is a normal dynamic user program: libastiautils is only shipped shared.
$clang --target="$target" -ffreestanding -fno-builtin -fPIE \
    -fno-stack-protector -fno-asynchronous-unwind-tables -mno-red-zone \
    -nostdlib -Wl,-Bdynamic -Wl,-pie -Wl,-e,_start \
    -Wl,--dynamic-linker=/lib/ld.astia.so -Wl,-rpath-link,"$sysroot/lib" \
    -o "$out/bin/devd" "$crt0" "$out"/obj/*.o \
    "$sysroot/lib/libc.so" -L"$sysroot/lib" -lastiautils "$builtins"

echo "built devd: $out/bin/devd"
