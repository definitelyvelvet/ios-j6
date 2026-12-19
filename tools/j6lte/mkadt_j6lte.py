#!/usr/bin/env python3
"""Build the Galaxy J6 (j6lte, Exynos7870) ADT for the A5XELTE-config XNU.

Derived from tools/mkadt_a5xelte.py. Values come from the J6's own Linux
device tree (2026-12-18 dump) and phone tests, see J6_PROGRESS.md.

First-boot scope: CPU0, GICv2, architected timer, 894 MiB RAM window,
720x1480 framebuffer console. Deliberately NOT published yet:
  - /a5xelte-emmc IS published (2026-12-19 review): the J6 controller matches
    the A5's (exynos dw-mshc, VERID 0x270a, 64-bit IDMAC so CLKSEL at 0xa8,
    64-bit data, fifo-depth 64). The driver picks partitions by GPT name after
    both GPT CRCs pass; with emmcroot=USERDATA it writes only inside USERDATA
    (p26 here) and only with emmcwrite=1. Never pass a5log=1 on the J6: that
    logger writes the start of GPT "SYSTEM" (Android system, p18 here).
  - gpu: Mali-T830 here, the A5 code drives a T720.
Boot with a5touch=0 a5keys=0 (those drivers poke A5 GPIO/I2C addresses;
0x104e0000 is the J6's GIC).
"""
import argparse
import os
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))
import adt          # noqa: E402
import mkadt        # noqa: E402
import a5xelte_identity  # noqa: E402

RAM_BASE = 0xb8000000          # matches shim/j6lte/loader.c
RAM_SIZE = 0x37e00000          # 894 MiB, up to 0xefe00000
FB_BASE, FB_W, FB_H = 0x67000000, 720, 1480


def set_prop(node, name, value):
    for i, (key, flags, _) in enumerate(node.props):
        if key == name:
            node.props[i] = (key, flags, value)
            return
    node.props.append((name, 0, value))


def child(node, name):
    for candidate in node.children:
        if candidate.prop('name') == mkadt.cstr(name):
            return candidate
    raise ValueError(f'missing donor ADT node {name}')


def build():
    root = mkadt.build(seed=os.urandom(64), qemu=True, donor_product=False)
    chosen = child(root, 'chosen')
    buttons = child(root, 'buttons')
    set_prop(buttons, 'home-button-type', mkadt.u32(0))
    set_prop(buttons, 'button-names', b''.join(mkadt.cstr(n) for n in
                                       ('volup', 'voldown', 'hold', 'home')))
    set_prop(chosen, 'dram-base', mkadt.u64(RAM_BASE))
    set_prop(chosen, 'dram-size', mkadt.u64(RAM_SIZE))
    set_prop(chosen, 'firmware-version', mkadt.cstr('j6lte-entry'))
    set_prop(chosen, 'system-firmware-version', mkadt.cstr('j6lte-entry'))

    cpus = child(root, 'cpus')
    cpu0 = child(cpus, 'cpu0')
    set_prop(cpu0, 'compatible', mkadt.cstr('arm,cortex-a53') + mkadt.cstr('ARM,v8'))
    set_prop(cpu0, 'reg', mkadt.u32(0))
    set_prop(cpu0, 'timebase-frequency', mkadt.u32(26000000))
    # J6 DT: cpu@0..3 and cpu@100..103 (two A53 clusters), PSCI.
    for logical in range(1, 8):
        cluster, core = divmod(logical, 4)
        cpus.children.append(mkadt.node(f'cpu{logical}', [
            ('device_type', mkadt.cstr('cpu')),
            ('compatible', mkadt.cstr('arm,cortex-a53') + mkadt.cstr('ARM,v8')),
            ('reg', mkadt.u32((cluster << 8) | core)),
            ('cpu-id', mkadt.u32(logical)),
            ('cluster-id', mkadt.u32(cluster)),
            ('cluster-type', mkadt.u32(0)),
            ('die-cluster-id', mkadt.u32(cluster)),
            ('cluster-core-id', mkadt.u32(core)),
            ('l2-cache-id', mkadt.u32(cluster)),
            ('l3-cache-id', mkadt.u32(0)),
            ('state', mkadt.cstr('stopped')),
            ('timebase-frequency', mkadt.u32(26000000)),
            ('clock-frequency', mkadt.u32(1586000000)),
            ('bus-frequency', mkadt.u32(100000000)),
            ('memory-frequency', mkadt.u32(1794000000)),
            ('peripheral-frequency', mkadt.u32(26000000)),
            ('fixed-frequency', mkadt.u32(26000000)),
        ]))

    arm_io = child(root, 'arm-io')
    set_prop(arm_io, 'device_type', mkadt.cstr('a5xelte-io'))
    set_prop(arm_io, 'compatible', mkadt.cstr('samsung,exynos7870-io') + mkadt.cstr('arm-io'))
    set_prop(arm_io, 'ranges', mkadt.u64(0, 0x10000000, 0xf0000000))
    arm_io.children = [n for n in arm_io.children if n.prop('name') == mkadt.cstr('wdt')]
    # J6 GIC-400: distributor 0x104e1000, CPU interface 0x104e2000 (arm-io relative).
    arm_io.children.append(mkadt.node('gic', [
        ('compatible', mkadt.cstr('arm,cortex-a15-gic')),
        ('interrupt-controller', mkadt.cstr('master')),
        ('virtual-timer-intid', mkadt.u32(27)),
        ('reg', mkadt.u64(0x04e1000, 0x1000, 0x04e2000, 0x1000)),
    ]))
    arm_io.children.append(mkadt.node('disp0', [
        ('device_type', mkadt.cstr('display-subsystem')),
        ('compatible', mkadt.cstr('samsung,j6lte-display')),
        ('canvas-width', mkadt.u32(FB_W)),
        ('canvas-height', mkadt.u32(FB_H)),
    ]))
    root.children = [n for n in root.children if n.prop('name') not in
                     (mkadt.cstr('sweet-fbcon'), mkadt.cstr('sweet-ufs'))]
    root.children.append(mkadt.node('a5xelte-fbcon', [
        ('reg', mkadt.u64(FB_BASE, FB_W * FB_H * 4)),
        ('width', mkadt.u32(FB_W)),
        ('height', mkadt.u32(FB_H)),
        ('stride', mkadt.u32(FB_W * 4)),
    ]))
    root.children.append(mkadt.node('a5xelte-emmc', [
        ('reg', mkadt.u64(0x13540000, 0x2000)),
    ]))
    root = a5xelte_identity.apply(root)
    # SweetPlatformExpert matches IONameMatch 'samsung,a5xelte' (first J6 boot
    # panicked: Unable to find driver for this platform: "D211AP").
    set_prop(root, 'compatible', b'D211AP\0iPhone10,5\0samsung,j6lte\0samsung,a5xelte\0samsung,exynos7870\0AppleARM\0')
    return root


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    blob = adt.serialize(build())
    args.output.write_bytes(blob)
    print(f'{args.output}: {len(blob)} bytes')
