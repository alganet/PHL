--TEST--
ip2long() refuses an octet with a leading zero, as inet_pton() does
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
foreach (["1.1.011.011", "127.0.0.1", "1.1.071.071", "0.0.0.0", "1.1.081.081", "192.168.0.0", "256.0.0.1", "192.168.0xa.5", "0.0.0.00", "1.2.3", "1.2.3.4.5", " 1.2.3.4", "1.2.3.4 ", "01.2.3.4", "1.2.3.04", "1..2.3", "", "255.255.255.255", "1.2.3.-4", "1.2.3.+4", "1.2.3.0004", "001.2.3.4"] as $ip) {
    echo json_encode($ip), ' ', json_encode(ip2long($ip)), "\n";
}
--EXPECT--
"1.1.011.011" false
"127.0.0.1" 2130706433
"1.1.071.071" false
"0.0.0.0" 0
"1.1.081.081" false
"192.168.0.0" 3232235520
"256.0.0.1" false
"192.168.0xa.5" false
"0.0.0.00" false
"1.2.3" false
"1.2.3.4.5" false
" 1.2.3.4" false
"1.2.3.4 " false
"01.2.3.4" false
"1.2.3.04" false
"1..2.3" false
"" false
"255.255.255.255" 4294967295
"1.2.3.-4" false
"1.2.3.+4" false
"1.2.3.0004" false
"001.2.3.4" false
