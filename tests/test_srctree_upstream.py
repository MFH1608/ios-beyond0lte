#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""UPSTREAM SUBMODULES= carries every path, not only the first token on the line."""
import pathlib, sys

R = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(R / 'tools'))
import srctree

mu = srctree.Config('boot/firmware/mu').up
assert mu['SUBMODULES'].split() == [
    'Binaries', 'Common/Mu', 'Common/Mu_OEM_Sample', 'Mu_Basecore', 'Silicium-ACPI',
    'Silicon/Silicium/OpensslPkg/Library/OpensslLib/openssl'], mu['SUBMODULES']
base = srctree.Config('boot/firmware/mu-basecore').up
assert len(base['SUBMODULES'].split()) == 7 and 'BaseTools/Source/C/BrotliCompress/brotli' in base['SUBMODULES']
print('srctree UPSTREAM parsing: all Mu and Mu_Basecore submodules PASS')
