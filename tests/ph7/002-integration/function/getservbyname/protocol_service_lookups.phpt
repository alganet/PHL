--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
getprotobyname(), getprotobynumber(), getservbyname() and getservbyport() read the system databases
--FILE--
<?php
// The protocol and service databases (getprotobyname(3) and friends).
var_dump(getprotobyname('tcp'), getprotobyname('udp'), getprotobyname('icmp'), getprotobyname('nope'));
var_dump(getprotobynumber(6), getprotobynumber(17), getprotobynumber(9999));
var_dump(getservbyname('http', 'tcp'), getservbyname('ssh', 'tcp'), getservbyname('domain', 'udp'), getservbyname('nope', 'tcp'), getservbyname('http', 'nope'));
var_dump(getservbyport(80, 'tcp'), getservbyport(22, 'tcp'), getservbyport(65000, 'tcp'), getservbyport(-1, 'tcp'));
var_dump(getprotobyname(''), getservbyname('', ''), getservbyport(80, ''));
foreach (['getprotobyname', 'getprotobynumber', 'getservbyname', 'getservbyport'] as $fn) {
    $r = new ReflectionFunction($fn);
    echo $fn, ' ', $r->getExtensionName(), ' (', implode(', ', array_map(fn($p) => $p->getType() . ' $' . $p->getName(), $r->getParameters())), '): ', $r->getReturnType(), "\n";
}
--EXPECT--
int(6)
int(17)
int(1)
bool(false)
string(3) "tcp"
string(3) "udp"
bool(false)
int(80)
int(22)
int(53)
bool(false)
bool(false)
string(4) "http"
string(3) "ssh"
bool(false)
bool(false)
bool(false)
bool(false)
bool(false)
getprotobyname standard (string $protocol): int|false
getprotobynumber standard (int $protocol): string|false
getservbyname standard (string $service, string $protocol): int|false
getservbyport standard (int $port, string $protocol): string|false
