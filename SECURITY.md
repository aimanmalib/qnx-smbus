# Security policy

`smb-piix4` starts as root to map 16 I/O ports and then, with `-U uid:gid`, keeps only the `io`,
`pathspace` and `public_channel` abilities and runs as that user. Anyone who can open `/dev/i2c<unit>` can
read and write every device on the SMBus, so keep the device node's owner and mode as strict as your system
needs. Only start the driver with a port base you have checked: it writes to the I/O ports given by `-p`.

To report a vulnerability, open a private security advisory on the GitHub repository
(Security tab, "Report a vulnerability"). Please do not file a public issue for security problems.
