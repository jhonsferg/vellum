<!-- Filled by the release workflow: each {{...}} is replaced, and a section
     with nothing to list is removed. -->
## Big changes

{{breaking}}

## New

{{features}}

## Fixed and improved

{{fixes}}

## Download

| System | File |
|---|---|
| Windows 10 and 11 | `vellum-{{version}}-windows-x64.exe` (installer) or `.zip` (portable) |
| Debian 13 | `vellum-{{version}}-debian13-amd64.deb` |
| Ubuntu 26.04 | `vellum-{{version}}-ubuntu26.04-amd64.deb` |
| Fedora 45 | `vellum-{{version}}-fedora45-x86_64.rpm` |
| Arch Linux | `vellum-{{version}}-arch-x86_64.pkg.tar.zst` |
| Other distributions | `vellum-{{version}}-x86_64.AppImage` |

vellum draws with Vulkan: it needs a graphics driver that provides it. The files are not signed,
so Windows SmartScreen warns before running the installer.

## Verify

`SHA256SUMS` lists the checksum of every file. To check that a file was built by this repository:

    gh attestation verify <file> --repo {{repository}}
