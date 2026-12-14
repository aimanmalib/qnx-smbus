/* SPDX-License-Identifier: Apache-2.0 */
/*
 * smbus-tool commands for devices other than EEPROMs (docs/decisions/0009):
 *   ipmi-id [addr]                 IPMI Get Device ID over SSIF (default 0x10)
 *   ipmi <addr> <netfn> <cmd> [byte...]   any IPMI request over SSIF
 *   edid <addr>                    read and decode a 128-byte EDID block
 * Messages are built and decoded by src/core/ssif.c; the bus operations are
 * the same devctl()s as the other commands, so the driver is unchanged.
 */
#ifndef QNX_SMBUS_SMBT_IPMI_H
#define QNX_SMBUS_SMBT_IPMI_H

int smbt_cmd_ipmi_id(int argc, char *argv[]);
int smbt_cmd_ipmi(int argc, char *argv[]);
int smbt_cmd_edid(int argc, char *argv[]);

#endif
