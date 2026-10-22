--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Parameter names php accepts though they look like superglobals: another engine's ($_HEADER), the CLI's ($argv, $argc), and auto-global names in another case
--FILE--
<?php
// Only php's auto-globals are refused as parameter names. A name that is a
// superglobal of some other engine, a CLI global, or an auto-global's name in
// another case is an ordinary parameter, and it shadows nothing.
function takes($_HEADER, $argv, $argc, $_get, $Globals) {
    return [$_HEADER, $argv, $argc, $_get, $Globals];
}
echo json_encode(takes('h', ['a'], 1, 'g', 'G')), "\n";
$f = fn($_Server) => $_Server * 2;
echo $f(21), "\n";
--EXPECT--
["h",["a"],1,"g","G"]
42
